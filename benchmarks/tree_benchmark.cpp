#include "smart_ptr/UnqPtr.hpp"
#include "tree/AVLTree.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

using Key = std::int64_t;
using Count = std::uint64_t;
using Tree = lab::AVLTree<Key>;
using Clock = std::chrono::steady_clock;

constexpr Count max_size = 100'000'000;
constexpr Count max_samples = 1'000'000;
constexpr const char* help =
    "Usage: tree_benchmark [--sizes N,N,...] [--samples N] [--repeats N]\n"
    "                      [--seed N] [--output FILE] [--machine DESCRIPTION]\n"
    "Default sizes: 10000,100000,1000000,10000000,100000000.\n"
    "Default sample cap: 100000. Search and erase sample 10% of each tree,\n"
    "with at least one key and at most the sample cap.\n"
    "Default seed: 42. Default repeats: 1. CSV goes to stdout by default.\n";

struct Options {
    UnqPtr<Count[]> sizes;
    std::size_t size_count = 0;
    Count samples = 100'000;
    Count seed = 42;
    Count repeats = 1;
    std::string output;
    std::string machine;
};

// Преобразует строку, если она целиком содержит беззнаковое целое число.
std::optional<Count> read_count(const std::string& value) {
    Count result = 0;
    const auto* end = value.data() + value.size();
    const auto [parsed_end, status] = std::from_chars(value.data(), end, result);
    if (status != decltype(status){} || parsed_end != end) {
        return std::nullopt;
    }
    return result;
}

// Читает целочисленный параметр запуска.
Count parse_count(const std::string& value, const std::string& option) {
    const auto result = read_count(value);
    if (!result) {
        throw std::invalid_argument(option + " expects an unsigned integer");
    }
    return *result;
}

// Разбирает список размеров деревьев.
void parse_sizes(Options& options, const std::string& value) {
    const auto count = std::count(value.begin(), value.end(), ',') + 1;
    options.sizes = MakeUnq<Count[]>(count);
    options.size_count = 0;
    std::size_t start = 0;
    for (;;) {
        const auto separator = value.find(',', start);
        const auto size = parse_count(value.substr(start, separator - start), "--sizes");
        if (size == 0 || size > max_size) {
            throw std::invalid_argument("sizes must be between 1 and 100000000");
        }
        for (std::size_t i = 0; i < options.size_count; ++i) {
            if (options.sizes[i] == size) {
                throw std::invalid_argument("--sizes contains a duplicate size");
            }
        }
        options.sizes[options.size_count++] = size;
        if (separator == std::string::npos) return;
        start = separator + 1;
    }
}

// Читает параметры замеров.
Options parse_options(int argc, char* argv[]) {
    Options options;
    for (int index = 1; index < argc; ++index) {
        const std::string option(argv[index]);
        if (++index == argc) {
            throw std::invalid_argument("missing value for " + option);
        }
        const std::string value(argv[index]);
        if (option == "--sizes") {
            parse_sizes(options, value);
        } else if (option == "--samples") {
            options.samples = parse_count(value, option);
            if (options.samples == 0 || options.samples > max_samples) {
                throw std::invalid_argument("--samples must be between 1 and 1000000");
            }
        } else if (option == "--seed") {
            options.seed = parse_count(value, option);
        } else if (option == "--repeats") {
            options.repeats = parse_count(value, option);
            if (options.repeats == 0) {
                throw std::invalid_argument("--repeats must be positive");
            }
        } else if (option == "--output") {
            options.output = value;
        } else if (option == "--machine") {
            options.machine = value;
        } else {
            throw std::invalid_argument("unknown option " + option);
        }
    }
    if (!options.sizes) parse_sizes(options, "10000,100000,1000000,10000000,100000000");
    return options;
}

// Вставляет ключи, начиная с медиан.
Count insert_medians(Tree& tree, Key begin, Key end) {
    if (begin == end) {
        return 0;
    }
    const Key middle = begin + (end - begin) / 2;
    const Count inserted = tree.insert(middle);
    const Count left = insert_medians(tree, begin, middle);
    const Count right = insert_medians(tree, middle + 1, end);
    return inserted + left + right;
}

// Формирует воспроизводимую выборку ключей.
UnqPtr<Key[]> sample_keys(Count size, Count count, Count seed) {
    // Берём по ключу из непересекающихся интервалов и перемешиваем выборку.
    std::mt19937_64 random(seed);
    auto keys = MakeUnq<Key[]>(count);
    for (Count index = 0; index < count; ++index) {
        const Count begin = index * size / count;
        const Count end = (index + 1) * size / count;
        keys[index] = static_cast<Key>(begin + random() % (end - begin));
    }
    for (Count remaining = count; remaining > 1; --remaining) {
        std::swap(keys[remaining - 1], keys[random() % remaining]);
    }
    return keys;
}

struct Measurement {
    const char* operation;
    Count operations;
    Clock::duration duration;
    Count checksum;
};

// Экранирует текстовое поле CSV.
std::string csv_string(const std::string& value) {
    std::string quoted(1, '"');
    for (const char character : value) {
        if (character == '"') {
            quoted += '"';
        }
        quoted += character;
    }
    quoted += '"';
    return quoted;
}

// Возвращает название и версию компилятора.
std::string compiler() {
#if defined(__clang__)
    return "Clang " __clang_version__;
#elif defined(_MSC_FULL_VER)
    return "MSVC " + std::to_string(_MSC_FULL_VER);
#elif defined(__GNUC__)
    return "GCC " __VERSION__;
#else
    return "unknown";
#endif
}

constexpr const char* build_type =
#if defined(LAB_BENCHMARK_BUILD_TYPE)
    LAB_BENCHMARK_BUILD_TYPE;
#elif defined(NDEBUG)
    "assertions off";
#else
    "assertions on";
#endif

// Значение 0 в CSV означает, что число логических процессоров неизвестно.
unsigned hardware_threads() {
    const char* value = std::getenv("NUMBER_OF_PROCESSORS");
    if (value == nullptr) {
        return 0;
    }
    const auto count = read_count(value).value_or(0);
    if (count > std::numeric_limits<unsigned>::max()) {
        return 0;
    }
    return static_cast<unsigned>(count);
}

class CsvResults {
public:
    // Записывает заголовок CSV и параметры прогона.
    CsvResults(std::ostream& output, const Options& options)
        : output_(output), metadata_(
              std::to_string(options.seed) + ',' + std::to_string(options.samples)
              + ",median_preorder,mt19937_64_stratified," + csv_string(build_type)
              + ',' + csv_string(compiler())
              + ',' + std::to_string(sizeof(void*) * std::numeric_limits<unsigned char>::digits)
              + ',' + std::to_string(hardware_threads())
              + ',' + csv_string(options.machine)) {
        output_ << "tree_size,repeat,operation,operations,elapsed_ms,ns_per_operation,checksum,"
                << "seed,sample_cap,key_order,probe_generator,build,compiler,pointer_bits,"
                << "hardware_threads,machine\n"
                << std::fixed << std::setprecision(9);
    }

    // Записывает результат одной серии.
    void write(Count size, Count repeat, const Measurement& result) {
        const auto elapsed = std::chrono::duration<double, std::milli>(result.duration).count();
        const auto per_operation = elapsed * 1'000'000 / static_cast<double>(result.operations);
        output_ << size << ',' << repeat << ',' << result.operation << ',' << result.operations
                << ',' << elapsed << ',' << per_operation << ',' << result.checksum
                << ',' << metadata_ << '\n';
    }

    // Завершает запись серии в CSV и проверяет результат.
    void flush() {
        if (!output_.flush()) {
            throw std::runtime_error("could not write benchmark CSV");
        }
    }

private:
    std::ostream& output_;
    std::string metadata_;
};

// Замеряет операции на дереве заданного размера.
void run_series(Count size, Count repeat, const Options& options, CsvResults& results) {
    const Count tenth = size < 10 ? 1 : size / 10;
    const Count sample_count = tenth < options.samples ? tenth : options.samples;
    const auto keys = sample_keys(size, sample_count, options.seed);
    Tree tree;

    const auto insert_start = Clock::now();
    const auto inserted = insert_medians(tree, 0, static_cast<Key>(size));
    const auto insert_elapsed = Clock::now() - insert_start;
    if (inserted != size || tree.size() != size) {
        throw std::runtime_error("unexpected node count after insertion");
    }

    Count hits = 0;
    Count found_sum = 0;
    const auto find_start = Clock::now();
    for (Count i = 0; i < sample_count; ++i) {
        const Key key = keys[i];
        const Key* found = tree.find(key);
        if (found != nullptr) {
            hits += *found == key;
            found_sum += static_cast<Count>(*found);
        }
    }
    const auto find_elapsed = Clock::now() - find_start;
    if (hits != sample_count) {
        throw std::runtime_error("search returned an incorrect result");
    }

    Count visited = 0;
    Count visited_sum = 0;
    bool ordered = true;
    const auto traversal_start = Clock::now();
    tree.for_each(lab::Traversal::lkp, [&](const Key& key) {
        ordered &= key == static_cast<Key>(visited);
        ++visited;
        visited_sum += static_cast<Count>(key);
    });
    const auto traversal_elapsed = Clock::now() - traversal_start;
    if (!ordered || visited != size || visited_sum != size * (size - 1) / 2) {
        throw std::runtime_error("in-order traversal returned an incorrect sequence");
    }

    Count erased = 0;
    const auto erase_start = Clock::now();
    for (Count i = 0; i < sample_count; ++i) {
        erased += tree.erase(keys[i]);
    }
    const auto erase_elapsed = Clock::now() - erase_start;
    for (Count i = 0; i < sample_count; ++i) {
        if (tree.find(keys[i])) throw std::runtime_error("erased key still present");
    }
    if (erased != sample_count || tree.size() != size - sample_count) {
        throw std::runtime_error("erase left an unexpected set of keys");
    }

    results.write(size, repeat, {"insert", size, insert_elapsed, inserted});
    results.write(size, repeat, {"find", sample_count, find_elapsed, found_sum});
    results.write(size, repeat, {"traversal", visited, traversal_elapsed, visited_sum});
    results.write(size, repeat, {"erase", sample_count, erase_elapsed, erased});
    results.flush();
}

} // namespace

// Запускает замеры и сохраняет результаты.
int main(int argc, char* argv[]) {
    try {
        if (argc == 2 && std::string(argv[1]) == "--help") {
            std::cout << help;
            return 0;
        }
        const auto options = parse_options(argc, argv);
        std::ofstream file;
        if (!options.output.empty()) {
            file.open(options.output);
            if (!file) {
                throw std::runtime_error("could not open output file " + options.output);
            }
        }
        CsvResults results(options.output.empty() ? std::cout : file, options);
        for (std::size_t i = 0; i < options.size_count; ++i) {
            const Count size = options.sizes[i];
            for (Count repeat = 0; repeat < options.repeats; ++repeat) {
                std::cerr << "tree_size=" << size << " repeat=" << repeat + 1 << '\n';
                run_series(size, repeat + 1, options, results);
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "Benchmark error: " << error.what() << '\n';
        return 1;
    }
}
