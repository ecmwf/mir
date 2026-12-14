// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


// Caches used from several threads, as mir can be (not its typical use): registered but disabled, run on demand
// (ctest -R mir_tests_unit_in_memory_cache_threads, or this executable)


#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "eckit/log/JSON.h"
#include "eckit/testing/Test.h"

#include "mir/caching/InMemoryCache.h"
#include "mir/caching/InMemoryCacheBase.h"
#include "mir/caching/InMemoryCacheStatistics.h"
#include "mir/caching/InMemoryCacheUsage.h"


namespace mir::tests::unit {


using caching::InMemoryCacheUsage;
using Cache = caching::InMemoryCache<int>;


// Use an entry (inserting it if missing) in a cache user scope, like a MIR job does
void use(Cache& cache, const std::string& key) {
    caching::InMemoryCacheStatistics statistics;
    caching::InMemoryCacheUser<int> user(cache, statistics);

    if (cache.find(key) == cache.end()) {
        cache.insert(key, new int(0));
        cache.footprint(key, InMemoryCacheUsage(10, 0));
    }
}


bool cached(const Cache& cache, const std::string& key) {
    return cache.find(key) != cache.end();
}

CASE("InMemoryCache used, reported and purged from several threads") {
    // reports (json) and purges walk the caches while jobs insert and evict entries: they lock as the jobs do
    Cache cache("test", 30, 30, "$MIR_TEST_CACHE_CAPACITY");

    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&cache, t]() {
            for (int i = 0; i < 2000; ++i) {
                use(cache, std::to_string(t) + "-" + std::to_string(i % 7));
            }
        });
    }

    threads.emplace_back([&cache]() {
        for (int i = 0; i < 2000; ++i) {
            std::ostringstream out;
            eckit::JSON j(out);
            caching::InMemoryCacheBase::json(j);
            caching::InMemoryCacheBase::purgeAll();
            cache.reserve(10, false);
        }
    });

    for (auto& thread : threads) {
        thread.join();
    }

    // consistent afterwards: without users, purging all empties it
    use(cache, "last");
    EXPECT(cached(cache, "last"));

    caching::InMemoryCacheBase::purgeAll();
    EXPECT(!cached(cache, "last"));
}


}  // namespace mir::tests::unit


int main(int argc, char** argv) {
    return eckit::testing::run_tests(argc, argv);
}
