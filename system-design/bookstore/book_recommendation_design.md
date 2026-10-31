# Book Recommendation System Design

## Overview

The system delivers relevant, personalized book recommendations to readers across the bookstore website, app, and email. It combines reader activity and declared preferences with book metadata, then selects and ranks books that are available and appropriate for each reader.

The design separates offline learning from online serving. Offline jobs learn from accumulated interactions and produce recommendation candidates and model artifacts. The online path uses the latest reader context to return recommendations quickly, with a fallback for new readers or unavailable models.

## Goals and Requirements

### Functional Requirements

- Recommend books for a reader on the home page, book detail pages, and other bookstore surfaces.
- Support personalized recommendations based on reading and purchase history, ratings, saved books, and declared interests.
- Provide non-personalized recommendations when a reader is new, signed out, or has insufficient history.
- Exclude books that are unavailable, blocked, already purchased where appropriate, or otherwise ineligible for the placement.
- Support recommendation explanations such as "Because you read..." when the evidence is clear.
- Allow readers to manage personalization preferences and delete or reset their recommendation history.

### Quality Attributes

- Return recommendations with low latency, targeting p95 under 200 ms for the online request path.
- Remain available if a personalization dependency is degraded by serving cached or popular-book recommendations.
- Incorporate recent reader activity without requiring every request to wait for model training.
- Protect personal data and enforce access controls across event, profile, and recommendation data.

## High-Level Architecture

```text
 Reader App / Website
          |
          v
 Recommendation API --- Identity / Consent
          |
          +--------------------> Recommendation Cache
          |                              |
          v                              v
 Candidate Retrieval ------------> Online Ranker
   |       |                            |
   |       +--> Similar Books           v
   +----------> Reader History     Eligibility Filter
   +----------> Trending / Popular      |
                                        v
                                  Ranked Books

 Reader Actions                       Book Catalog
 (view, save, rate, buy)               |
          |                             +--> Metadata / availability
          v
 Event Collector <-----------------------+
          |
          v
 Event Stream / Queue
     |              |
     v              v
 Stream Features   Data Lake / Warehouse
     |              |
     +--> Online    +--> Offline Training & Evaluation
          Features          |
                            +--> Candidate / Model Registry
                            +--> Recommendation Store
```

## Components

- **Recommendation API**: Authenticates the request, resolves the reader and placement, applies consent settings, and orchestrates retrieval, ranking, filtering, and response formatting.
- **Identity and Consent**: Supplies a stable reader identifier when available and indicates whether personalization is allowed. Anonymous requests use session-scoped signals only when permitted.
- **Event Collector**: Accepts product events such as book impressions, detail views, saves, ratings, purchases, and explicit preference changes. Events include timestamps and context such as placement and request ID.
- **Event Stream and Data Lake**: Buffers events for near-real-time processing and stores durable history for training, audits, and offline analysis. Events are validated, deduplicated, and governed by retention rules.
- **Feature Processing**: Computes recent reader interests and book attributes. Stream processing updates fast-changing features; batch jobs produce longer-term aggregates and training data.
- **Candidate Retrieval**: Fetches a bounded set of plausible books from multiple sources: books similar to items the reader liked, books matching reader interests, collaborative-filtering results, and trending or editorial lists.
- **Online Ranker**: Scores candidates for the current reader and placement using features such as topic affinity, similarity, freshness, popularity, prior interactions, and availability. It can begin with weighted rules and later use a trained ranking model.
- **Eligibility and Diversity Filter**: Applies catalog availability, age or regional restrictions, placement rules, and purchase exclusions. It also limits near-duplicates and balances topics, authors, and publishers to avoid repetitive lists.
- **Recommendation Store and Cache**: Holds precomputed candidates or ranked lists for quick retrieval. Cache keys include reader, placement, and model/version context; entries have a short TTL and are invalidated when important profile or catalog changes occur.
- **Catalog Service**: Provides canonical book metadata, formats, publication details, and current availability. The recommendation service does not treat stale recommendation-store data as authoritative for availability.
- **Training and Evaluation**: Builds models from eligible historical events, validates them against holdout data and online experiments, and publishes versioned artifacts through a model registry.

## Data and Signals

### Reader Signals

- Explicit preferences: selected genres, followed authors, preferred languages, and excluded topics.
- Positive implicit signals: saves, ratings, completed reads if available, and purchases.
- Lower-confidence signals: impressions, clicks, and short-lived detail views.
- Negative signals: dismissals, low ratings, and explicit "not interested" actions.

Signals should be weighted by intent and recency. An impression is not equivalent to a purchase or explicit rating. Repeated impressions without engagement may be used to reduce repeated exposure, but should not be treated as a strong dislike on their own.

### Book Features

Book records include stable book and edition identifiers, title, authors, subjects or genres, language, publication date, formats, audience restrictions, and availability. Text-derived features such as descriptions or embeddings may enrich similarity retrieval, but the catalog remains the source of truth for displayed details and eligibility.

### Example Event

```json
{
  "event_id": "evt-unique-id",
  "reader_id": "reader-123",
  "event_type": "save",
  "book_id": "book-456",
  "occurred_at": "2026-09-29T12:00:00Z",
  "source": "book_detail",
  "request_id": "rec-request-789"
}
```

Events should be versioned and validated. Avoid placing unnecessary personally identifiable information in event payloads; use pseudonymous identifiers and enforce retention and deletion policies.

## Recommendation Flow

1. The client requests recommendations with a placement, page context, and optional limit. The request carries authenticated identity where available.
2. The API checks identity, consent, and request limits. If personalization is disabled, it selects an appropriate non-personalized list.
3. Candidate retrieval obtains a bounded pool from cached recommendations and available retrieval sources. Recent session or stream features may augment the reader profile.
4. The online ranker scores candidates for the reader and placement. If the model or feature service is unavailable, a deterministic fallback ranks candidates using available signals.
5. The eligibility filter rechecks current availability and applicable policy constraints, removes excluded or previously purchased books when appropriate, and applies diversity rules.
6. The API returns book identifiers, ordering, optional explanations, and a request ID. The client loads canonical book details from the catalog and records recommendation impressions against that request ID.
7. Subsequent actions are collected as events and used by stream processing and later offline training.

## API Sketch

### Get Recommendations

`GET /v1/readers/{readerId}/recommendations?placement=home&limit=20`

Example response:

```json
{
  "request_id": "rec-request-789",
  "items": [
    {
      "book_id": "book-456",
      "reason": "Similar to books you saved",
      "position": 1
    }
  ],
  "model_version": "ranker-12"
}
```

The endpoint should validate limits, avoid exposing internal scores, and return an empty or fallback result rather than fail the page when optional personalization services are unavailable.

### Record Feedback

`POST /v1/recommendation-events`

The client records impressions, dismissals, clicks, and other feedback with the recommendation request ID and item position. Purchases and other authoritative events should come from trusted bookstore services rather than being accepted as client assertions.

## Training and Ranking Strategy

Start with a reliable baseline: popularity by category, book-to-book similarity, and reader genre or author affinity. This provides useful results for sparse histories and a comparison point for more advanced models.

As data grows, train collaborative-filtering or learning-to-rank models using time-aware training and validation splits. Exclude future events from features and labels to prevent leakage. Optimize for meaningful outcomes such as saves, positive ratings, and purchases, while monitoring that popularity does not overwhelm relevance or exposure diversity.

Candidate generation prioritizes recall and speed; ranking prioritizes relevance and placement context. Keep these stages independently versioned so retrieval and ranking can be improved separately.

## Cold Start and Fallbacks

- **New reader**: Use selected interests, current session context, and broadly useful or editorial recommendations. Do not fabricate a detailed preference profile.
- **New book**: Use catalog metadata, content similarity, and a controlled exploration allocation to gather initial feedback.
- **Signed-out reader**: Use non-personalized or consented session-level signals, depending on policy.
- **Sparse or stale profile**: Blend personalized candidates with current popular and editorial books.
- **Dependency failure**: Return a cached list or placement-specific popular books; keep catalog eligibility checks where possible.

## Privacy, Security, and Abuse Prevention

- Make personalization consent explicit and honor opt-out immediately in online serving.
- Provide a way to inspect, reset, or delete profile data, and propagate deletion to derived stores and training datasets according to the retention policy.
- Minimize data collection, pseudonymize identifiers, encrypt data in transit and at rest, and restrict access by service role.
- Apply retention limits to raw events and avoid using sensitive attributes to infer reader interests.
- Rate-limit feedback endpoints and validate event sources to reduce fabricated or automated interaction signals.
- Log request IDs, model versions, and operational outcomes without logging unnecessary personal data.

## Scalability and Reliability

- Scale API instances horizontally and keep request handling stateless.
- Bound candidate-set size and use indexed or approximate-nearest-neighbor retrieval for large similarity indexes.
- Cache by reader and placement with short TTLs; use a shared cache for cross-instance reuse and a local fallback for transient cache failures.
- Separate online feature serving from offline training so training load cannot impact request latency.
- Use event queues to absorb bursts and retry transient processing failures. Make consumers idempotent using event IDs.
- Set timeouts and circuit breakers for optional retrieval sources. Return partial results when a source is slow rather than allowing it to block the entire response.
- Monitor queue lag, feature freshness, cache hit rate, candidate counts, p95/p99 latency, error rate, and fallback rate.

## Evaluation and Rollout

Offline evaluation should include ranking quality (such as NDCG or recall at K), catalog coverage, diversity, freshness, and performance across reader-history sizes. Offline metrics are screening tools; an online controlled experiment is needed to measure real reader outcomes.

Run a holdout or A/B test with guardrails for latency, errors, hides or dismissals, repeated exposure, and distribution across books and publishers. Attribute outcomes to recommendation impressions using request IDs, and distinguish exposure from engagement. Roll out model versions gradually and retain a fast rollback path.

## Key Tradeoffs

- **Precomputed lists vs. request-time ranking**: Precomputation reduces latency and cost but can become stale. A hybrid approach caches candidates and applies lightweight request-time ranking and eligibility checks.
- **Personalization vs. privacy**: More history can improve relevance but increases data sensitivity. Collect only useful signals, honor consent, and support deletion.
- **Relevance vs. diversity**: A narrow relevance objective can repeatedly show similar popular titles. Apply diversity constraints and monitor coverage alongside engagement.
- **Freshness vs. stability**: Recent signals improve responsiveness but can overreact to one-off activity. Blend short-term context with longer-term interests and cap signal influence.
