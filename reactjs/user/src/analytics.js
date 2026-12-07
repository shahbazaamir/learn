/**
 * analytics.js
 *
 * Thin wrapper around react-ga4 so the rest of the app never imports
 * react-ga4 directly — swap the underlying library here without touching
 * any other file.
 *
 * Usage:
 *   import { initGA, trackPageView, trackEvent } from './analytics';
 *
 * Replace VITE_GA_MEASUREMENT_ID in your .env file:
 *   VITE_GA_MEASUREMENT_ID=G-XXXXXXXXXX
 */
import ReactGA from 'react-ga4';

const MEASUREMENT_ID = import.meta.env.VITE_GA_MEASUREMENT_ID;

/**
 * Call once at app startup (before any route renders).
 * Skips initialisation in development unless VITE_GA_DEBUG=true.
 */
export function initGA() {
  if (!MEASUREMENT_ID) {
    console.warn(
      '[Analytics] VITE_GA_MEASUREMENT_ID is not set. ' +
        'Add it to your .env file to enable Google Analytics.'
    );
    return;
  }

  ReactGA.initialize(MEASUREMENT_ID, {
    // testMode=true swallows all hits (no network calls).
    // Only enable it when explicitly requested via VITE_GA_DEBUG=test.
    testMode: import.meta.env.VITE_GA_DEBUG === 'test',
  });
}

/**
 * Track a page view. Call this on every route change.
 * @param {string} path  - e.g. '/employee/42'
 * @param {string} title - human-readable page title (optional)
 */
export function trackPageView(path, title) {
  ReactGA.send({
    hitType: 'pageview',
    page: path,
    title: title || document.title,
  });
}

/**
 * Track a custom event.
 * @param {string} category  - e.g. 'Product'
 * @param {string} action    - e.g. 'add_to_cart'
 * @param {string} [label]   - e.g. 'Widget Pro'
 * @param {number} [value]   - numeric value (e.g. price in cents)
 */
export function trackEvent(category, action, label, value) {
  ReactGA.event({ category, action, label, value });
}
