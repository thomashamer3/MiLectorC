#include "milector/book.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "milector/hash.h"

const char *milector_book_status_to_string(milector_reading_status status)
{
    switch (status)
    {
    case MILECTOR_STATUS_UNREAD:
        return "unread";
    case MILECTOR_STATUS_READING:
        return "reading";
    case MILECTOR_STATUS_FINISHED:
        return "finished";
    }
    return "unread";
}

milector_reading_status milector_book_status_from_string(const char *value)
{
    if (value == NULL)
    {
        return MILECTOR_STATUS_UNREAD;
    }
    if (strcmp(value, "reading") == 0)
    {
        return MILECTOR_STATUS_READING;
    }
    if (strcmp(value, "finished") == 0)
    {
        return MILECTOR_STATUS_FINISHED;
    }
    return MILECTOR_STATUS_UNREAD;
}

void milector_book_generate_id(char *out, size_t size, const char *seed)
{
    static unsigned long counter = 0;

    if (out == NULL || size == 0)
    {
        return;
    }

    unsigned long long stamp = (unsigned long long)time(NULL);
    unsigned long long seq = (unsigned long long)(++counter);
    unsigned long long entropy = (unsigned long long)(uintptr_t)out;
    size_t seed_len = seed != NULL ? strlen(seed) : 0;

    milector_hash first;
    milector_hash_init(&first);
    if (seed_len > 0)
    {
        milector_hash_update(&first, seed, seed_len);
    }
    milector_hash_update(&first, &stamp, sizeof stamp);
    milector_hash_update(&first, &seq, sizeof seq);
    milector_hash_update(&first, &entropy, sizeof entropy);

    milector_hash second;
    milector_hash_init(&second);
    unsigned long long salt = 0x9E3779B97F4A7C15ULL;
    milector_hash_update(&second, &salt, sizeof salt);
    if (seed_len > 0)
    {
        milector_hash_update(&second, seed, seed_len);
    }
    milector_hash_update(&second, &stamp, sizeof stamp);
    milector_hash_update(&second, &seq, sizeof seq);
    milector_hash_update(&second, &entropy, sizeof entropy);

    char part1[MILECTOR_HASH_HEX_MAX];
    char part2[MILECTOR_HASH_HEX_MAX];
    milector_hash_hex(&first, part1, sizeof part1);
    milector_hash_hex(&second, part2, sizeof part2);

    snprintf(out, size, "%s%s", part1, part2);
}
