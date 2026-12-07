#ifndef BOOK_FIELDS_H
#define BOOK_FIELDS_H

/* Shared JSON mapping for book lookups, mutations, and search results. */
#define BOOK_JSON "json_object('isbn', ISBN, 'title', Book_Title, 'author', Book_Author, " \
    "'publication_year', Year_Of_Publication, 'publisher', Publisher, " \
    "'image_url_s', Image_URL_S, 'image_url_m', Image_URL_M, 'image_url_l', Image_URL_L)"
#endif
