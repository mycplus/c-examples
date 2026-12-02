/* test_bloom_filter.c - tests for src/bloom_filter.c.
 * Build: gcc -std=c11 -Wall -Wextra -pedantic test_bloom_filter.c -o
 *        test_bloom_filter
 *
 * The source file is included with main() renamed, so the tests exercise the
 * same file the article shows rather than a copy.
 *
 * The tests cover the init and free contract, empty-filter calls, insert and
 * query with the probably-present return, the exact splitmix64 hash values of
 * a second implementation, the LSB-first bit layout, clear, the maintained set
 * bit count against an independent popcount, a deterministic differential run
 * against a boolean model, and the demo contract. Every filter is freed, so
 * the tests are LeakSanitizer clean.
 */
#define main bloom_filter_demo_main
#include "../src/bloom_filter.c"
#undef main

enum {
    DEMO_BITS = 64,
    DEMO_HASHES = 3,
    MODEL_BITS = 512,
    MODEL_KEYS = 100,
    MODEL_OPS = 20000,
    COUNT_SWEEP_INSERTS = 50
};

#define COUNT(n) ((size_t)(n))

static int failures = 0;

static void check(bool ok, const char *expr, int line)
{
    if (!ok) {
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, line, expr);
        failures++;
    }
}
#define CHECK(cond) check((cond), #cond, __LINE__)

/* A second implementation of the splitmix64 finalizer and the two hashes,
 * written from the shared contract rather than taken from the source, so a
 * drift in either copy fails the hash test. */
static uint64_t reference_mix(uint64_t value)
{
    value ^= value >> 30;
    value *= UINT64_C(0xBF58476D1CE4E5B9);
    value ^= value >> 27;
    value *= UINT64_C(0x94D049BB133111EB);
    value ^= value >> 31;
    return value;
}

static void reference_hashes(int key, uint64_t *h1, uint64_t *h2)
{
    uint64_t widened = (uint64_t)key;

    *h1 = reference_mix(widened ^ UINT64_C(0x9E3779B97F4A7C15));
    *h2 = reference_mix(widened ^ UINT64_C(0xBF58476D1CE4E5B9)) | UINT64_C(1);
}

static size_t reference_index(uint64_t h1, uint64_t h2, size_t i, size_t bits)
{
    return (size_t)((h1 + (uint64_t)i * h2) % (uint64_t)bits);
}

/* An independent popcount of a byte array, used to check bf_set_bits. */
static size_t popcount_bytes(const unsigned char *bytes, size_t count)
{
    size_t total = 0;
    size_t i;

    for (i = 0; i < count; ++i) {
        unsigned char byte = bytes[i];

        while (byte != 0u) {
            total += (size_t)(byte & 1u);
            byte >>= 1;
        }
    }
    return total;
}

static size_t filter_popcount(const BloomFilter *filter)
{
    return popcount_bytes(filter->bits, (filter->bit_count + 7) / 8);
}

static void test_init_and_free(void)
{
    BloomFilter filter;

    CHECK(!bf_init(&filter, 0, 3));
    CHECK(!bf_init(&filter, 64, 0));
    CHECK(!bf_init(&filter, (size_t)-1, 3));
    CHECK(bf_init(&filter, DEMO_BITS, DEMO_HASHES));
    CHECK(bf_bits(&filter) == COUNT(DEMO_BITS));
    CHECK(bf_hashes(&filter) == COUNT(DEMO_HASHES));
    CHECK(bf_size(&filter) == COUNT(0));
    CHECK(bf_set_bits(&filter) == COUNT(0));
    CHECK(!bf_contains(&filter, 10));
    CHECK(filter_popcount(&filter) == COUNT(0));

    bf_free(&filter);
    CHECK(filter.bits == NULL);
    CHECK(bf_bits(&filter) == COUNT(0));
    CHECK(bf_hashes(&filter) == COUNT(0));
    CHECK(bf_size(&filter) == COUNT(0));
    CHECK(bf_set_bits(&filter) == COUNT(0));
    CHECK(!bf_contains(&filter, 10));
    CHECK(!bf_insert(&filter, 10));
    bf_free(&filter);
    CHECK(filter.bits == NULL);

    CHECK(bf_init(&filter, 1, 1));
    CHECK(bf_bits(&filter) == COUNT(1));
    CHECK(bf_hashes(&filter) == COUNT(1));
    CHECK(!bf_insert(&filter, 7));
    CHECK(bf_contains(&filter, 7));
    CHECK(bf_size(&filter) == COUNT(1));
    CHECK(bf_set_bits(&filter) == COUNT(1));
    bf_free(&filter);
}

static void test_insert_and_contains(void)
{
    BloomFilter filter;

    CHECK(bf_init(&filter, DEMO_BITS, DEMO_HASHES));
    CHECK(!bf_insert(&filter, 10));
    CHECK(bf_size(&filter) == COUNT(1));
    CHECK(bf_contains(&filter, 10));
    CHECK(bf_insert(&filter, 10));
    CHECK(bf_size(&filter) == COUNT(2));
    CHECK(!bf_insert(&filter, 20));
    CHECK(!bf_insert(&filter, 30));
    CHECK(bf_size(&filter) == COUNT(4));
    CHECK(bf_contains(&filter, 10));
    CHECK(bf_contains(&filter, 20));
    CHECK(bf_contains(&filter, 30));
    CHECK(bf_insert(&filter, 20));
    CHECK(bf_insert(&filter, 30));
    CHECK(bf_size(&filter) == COUNT(6));
    bf_free(&filter);
}

/* The exact mix values and h1/h2 pairs, checked against the second
 * implementation, and the index formula over several bit counts. */
static void test_hash_contract(void)
{
    static const uint64_t inputs[] = {
        UINT64_C(0), UINT64_C(1), UINT64_C(42), UINT64_C(0xFFFFFFFF),
        UINT64_C(0x9E3779B97F4A7C15), UINT64_C(0xBF58476D1CE4E5B9),
        UINT64_C(0x94D049BB133111EB), UINT64_MAX
    };
    static const int keys[] = {0, 1, 7, 10, 99, 100, -1, -100, 1000000};
    static const size_t bit_counts[] = {1, 7, 8, 64, 100, 512};
    size_t i;
    size_t j;

    for (i = 0; i < sizeof inputs / sizeof inputs[0]; ++i)
        CHECK(bf_mix(inputs[i]) == reference_mix(inputs[i]));
    for (i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
        uint64_t h1;
        uint64_t h2;
        uint64_t want_h1;
        uint64_t want_h2;

        bf_hash_pair(keys[i], &h1, &h2);
        reference_hashes(keys[i], &want_h1, &want_h2);
        CHECK(h1 == want_h1);
        CHECK(h2 == want_h2);
        CHECK((h2 & UINT64_C(1)) == UINT64_C(1));
        for (j = 0; j < sizeof bit_counts / sizeof bit_counts[0]; ++j) {
            size_t index = bf_index(h1, h2, (size_t)5, bit_counts[j]);

            CHECK(index == reference_index(h1, h2, COUNT(5), bit_counts[j]));
            CHECK(index < bit_counts[j]);
        }
    }
}

/* The bit an insert marks must be byte index / 8, bit index % 8, lowest bit
 * first, and the set of set bits must be exactly the reference index set. Every
 * key uses a fresh filter, so a false positive from an earlier key cannot
 * change the expected count. */
static void test_bit_layout(void)
{
    static const int keys[] = {10, 20, 30, 40, -5, 1000000};
    BloomFilter filter;
    size_t key_index;

    for (key_index = 0; key_index < sizeof keys / sizeof keys[0]; ++key_index) {
        uint64_t h1;
        uint64_t h2;
        size_t expected = 0;
        size_t i;

        CHECK(bf_init(&filter, DEMO_BITS, DEMO_HASHES));
        reference_hashes(keys[key_index], &h1, &h2);
        for (i = 0; i < DEMO_HASHES; ++i) {
            size_t index = reference_index(h1, h2, i, COUNT(DEMO_BITS));
            size_t j;
            bool duplicate = false;

            for (j = 0; j < i; ++j) {
                if (reference_index(h1, h2, j, COUNT(DEMO_BITS)) == index)
                    duplicate = true;
            }
            if (!duplicate)
                expected++;
        }
        CHECK(!bf_insert(&filter, keys[key_index]));
        for (i = 0; i < DEMO_HASHES; ++i) {
            size_t index = reference_index(h1, h2, i, COUNT(DEMO_BITS));

            CHECK((filter.bits[index / 8] &
                   (unsigned char)(1u << (index % 8))) != 0u);
        }
        CHECK(filter_popcount(&filter) == expected);
        CHECK(bf_set_bits(&filter) == expected);
        CHECK(bf_contains(&filter, keys[key_index]));
        bf_free(&filter);
    }
}

static void test_clear(void)
{
    static const int keys[] = {10, 20, 30};
    BloomFilter filter;
    size_t i;

    CHECK(bf_init(&filter, DEMO_BITS, DEMO_HASHES));
    for (i = 0; i < sizeof keys / sizeof keys[0]; ++i)
        CHECK(!bf_insert(&filter, keys[i]));
    CHECK(bf_size(&filter) == COUNT(3));
    CHECK(bf_set_bits(&filter) != COUNT(0));
    bf_clear(&filter);
    CHECK(bf_size(&filter) == COUNT(0));
    CHECK(bf_set_bits(&filter) == COUNT(0));
    CHECK(filter_popcount(&filter) == COUNT(0));
    CHECK(bf_bits(&filter) == COUNT(DEMO_BITS));
    CHECK(bf_hashes(&filter) == COUNT(DEMO_HASHES));
    for (i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
        CHECK(!bf_contains(&filter, keys[i]));
        CHECK(!bf_insert(&filter, keys[i]));
        CHECK(bf_contains(&filter, keys[i]));
    }
    CHECK(bf_size(&filter) == COUNT(3));
    bf_free(&filter);
}

/* The maintained set-bit count must equal an independent popcount after every
 * insert of the sweep, and it can never exceed the bit count. */
static void test_set_bits(void)
{
    BloomFilter filter;
    int key;

    CHECK(bf_init(&filter, 256, 4));
    for (key = 0; key < COUNT_SWEEP_INSERTS; ++key) {
        bf_insert(&filter, key);
        CHECK(bf_set_bits(&filter) == filter_popcount(&filter));
        CHECK(bf_set_bits(&filter) <= COUNT(256));
    }
    bf_clear(&filter);
    CHECK(bf_set_bits(&filter) == COUNT(0));
    CHECK(filter_popcount(&filter) == COUNT(0));
    bf_free(&filter);
}

/* A deterministic differential run: 20,000 insert, query and clear calls
 * against a boolean model. A key in the model must always be reported present;
 * size counts the inserts since the last clear; the set-bit count equals the
 * popcount; a clear empties both the model and the filter. */
static unsigned long long random_state = UINT64_C(88172645463325252);

static unsigned long long next_random(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 7;
    random_state ^= random_state << 17;
    return random_state;
}

static unsigned next_below(unsigned bound)
{
    return (unsigned)(next_random() % (unsigned long long)bound);
}

static bool model[MODEL_KEYS];

static void test_random_differential(void)
{
    BloomFilter filter;
    size_t inserts = 0;
    size_t step;
    int key;

    for (key = 0; key < MODEL_KEYS; ++key)
        model[key] = false;
    CHECK(bf_init(&filter, MODEL_BITS, 3));
    for (step = 0; step < MODEL_OPS; ++step) {
        unsigned action = next_below(100);

        if (action < 20) {
            bf_clear(&filter);
            inserts = 0;
            for (key = 0; key < MODEL_KEYS; ++key)
                model[key] = false;
        } else if (action < 60) {
            key = (int)next_below(MODEL_KEYS);
            bf_insert(&filter, key);
            inserts++;
            model[key] = true;
        } else {
            key = (int)next_below(MODEL_KEYS);
            if (model[key])
                CHECK(bf_contains(&filter, key));
        }
        CHECK(bf_size(&filter) == inserts);
        CHECK(bf_set_bits(&filter) == filter_popcount(&filter));
        if (failures != 0)
            break;
    }
    for (key = 0; key < MODEL_KEYS; ++key) {
        if (model[key])
            CHECK(bf_contains(&filter, key));
    }
    bf_free(&filter);
}

/* The operations and values the demo prints, checked as a unit. */
static void test_demo_contract(void)
{
    static const int inserted[] = {10, 20, 30, 40};
    BloomFilter filter;
    size_t i;

    CHECK(bf_init(&filter, 64, 3));
    CHECK(bf_bits(&filter) == COUNT(64));
    CHECK(bf_hashes(&filter) == COUNT(3));
    bf_insert(&filter, 10);
    bf_insert(&filter, 20);
    bf_insert(&filter, 30);
    CHECK(bf_size(&filter) == COUNT(3));
    CHECK(bf_contains(&filter, 10));
    CHECK(bf_contains(&filter, 20));
    CHECK(bf_contains(&filter, 30));
    bf_insert(&filter, 40);
    CHECK(bf_size(&filter) == COUNT(4));
    CHECK(bf_contains(&filter, 40));
    CHECK((double)bf_bits(&filter) / (double)bf_size(&filter) == 16.0);
    for (i = 0; i < sizeof inserted / sizeof inserted[0]; ++i)
        CHECK(bf_contains(&filter, inserted[i]));
    bf_clear(&filter);
    CHECK(bf_size(&filter) == COUNT(0));
    CHECK(bf_set_bits(&filter) == COUNT(0));
    CHECK(!bf_contains(&filter, 10));
    bf_free(&filter);
}

int main(void)
{
    test_init_and_free();
    test_insert_and_contains();
    test_hash_contract();
    test_bit_layout();
    test_clear();
    test_set_bits();
    test_random_differential();
    test_demo_contract();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return EXIT_FAILURE;
    }
    puts("test_bloom_filter: all tests passed");
    return EXIT_SUCCESS;
}
