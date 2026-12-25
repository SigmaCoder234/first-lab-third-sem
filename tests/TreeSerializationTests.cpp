#include "TestSupport.hpp"
#include "tree/TreeSerialization.hpp"

#include <cmath>
#include <complex>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

struct CustomValue {
    std::string text;

    // Создаёт тестовое значение из строки.
    explicit CustomValue(std::string value) : text(std::move(value)) {}
    // Запрещает копирование значения.
    CustomValue(const CustomValue&) = delete;
    // Разрешает перемещение значения.
    CustomValue(CustomValue&&) = default;
};

struct CustomCompare {
    // Сравнивает тестовые значения по тексту.
    bool operator()(const CustomValue& left, const CustomValue& right) const {
        return left.text < right.text;
    }
};

} // namespace

template<>
struct lab::ValueCodec<CustomValue> {
    // Возвращает текст тестового значения.
    static std::string encode(const CustomValue& value) { return value.text; }
    // Создаёт тестовое значение из текста.
    static CustomValue decode(lab::TextView value) { return CustomValue(value.str()); }
};

namespace {

constexpr lab::TextView preorder = "{K}(L)[P]";

// Проверяет все 6 порядков обхода и 6 перестановок скобок.
void verify_all_formats() {
    lab::AVLTree<std::int64_t> tree;
    for (int key : {8, 3, 10, 6, 7, 9}) {
        tree.insert(key);
    }
    const auto original = lab::serialize(tree, preorder);
    for (const char* parts : {"KLP", "KPL", "LKP", "LPK", "PKL", "PLK"}) {
        for (const char* brackets : {"([{", "({[", "[({", "[{(", "{([", "{[("}) {
            std::string format;
            for (int i = 0; i < 3; ++i) {
                const char open = brackets[i];
                format += open;
                format += parts[i];
                format += open == '(' ? ')' : open == '[' ? ']' : '}';
            }
            const auto text = lab::serialize(tree, format);
            auto restored = lab::deserialize<std::int64_t>(text, format);
            CHECK(lab::serialize(restored, preorder) == original);
            CHECK(restored.size() == 6);
            CHECK(lab::test::check_avl(restored.root()) == tree.height());
            using Access = lab::detail::TreeSerializationAccess<std::int64_t, std::less<std::int64_t>>;
            CHECK(Access::root(restored).GetReferenceCount() == 1);
            CHECK(Access::left(*Access::root(restored)).GetReferenceCount() == 1);
            CHECK(restored.erase(8));
            CHECK(restored.root()->value() == 9);
            lab::test::check_avl(restored.root());
            CHECK(tree.root()->value() == 8);
        }
    }
}

// Проверяет сохранение формы при разных обходах.
void verify_shape_and_formats() {
    lab::AVLTree<std::int64_t> tree;
    for (const auto value : {8, 3, 10}) {
        tree.insert(value);
    }
    const lab::TextView cyrillic_preorder(reinterpret_cast<const char*>(u8"{К}(Л)[П]"));
    CHECK(lab::serialize(tree, cyrillic_preorder) == R"raw({"8"}({"3"}(#)[#])[{"10"}(#)[#]])raw");
    CHECK(lab::serialize(tree, "[L]{K}(P)") == R"raw([[#]{"3"}(#)]{"8"}([#]{"10"}(#)))raw");

    tree.insert(6);
    tree.insert(4);
    tree.insert(14);
    const auto canonical = lab::serialize(tree, preorder);
    constexpr lab::TextView formats[]{preorder, "(K){P}[L]", "[L]{K}(P)", "{L}[P](K)", "[P](L){K}", "(P){K}[L]"};
    for (const auto format : formats) {
        const auto text = lab::serialize(tree, format);
        const auto restored = lab::deserialize<std::int64_t>(text, format);
        CHECK(restored.size() == tree.size());
        CHECK(lab::serialize(restored, preorder) == canonical);
        CHECK(lab::serialize(restored, format) == text);
    }

    const lab::TextView cyrillic_inorder(reinterpret_cast<const char*>(u8"[Л]{К}(П)"));
    const auto restored = lab::deserialize<std::int64_t>(lab::serialize(tree, cyrillic_inorder), cyrillic_inorder);
    CHECK(lab::serialize(restored, preorder) == canonical);
    CHECK(lab::serialize(lab::AVLTree<std::int64_t>{}, preorder) == "#");
    CHECK(lab::deserialize<std::int64_t>("#", preorder).empty());
}

// Проверяет запись и чтение дерева данного типа.
template<class T, class Compare = std::less<T>>
void verify_roundtrip(const T& root, const T& child, Compare compare = {}) {
    lab::AVLTree<T, Compare> tree(compare);
    tree.insert(root);
    tree.insert(child);
    const auto text = lab::serialize(tree, "[P](L){K}");
    const auto restored = lab::deserialize<T, Compare>(text, "[P](L){K}", compare);
    CHECK(restored.size() == 2);
    CHECK(restored.root()->value() == root);
    CHECK(restored.root()->left()->value() == child);
}

// Проверяет кодеки встроенных и пользовательского типов.
void verify_codecs() {
    verify_roundtrip(std::numeric_limits<std::int64_t>::max(), std::numeric_limits<std::int64_t>::min());
    verify_roundtrip(std::nextafter(1.0, 2.0), std::numeric_limits<double>::denorm_min());
    verify_roundtrip(std::complex<double>{1.2, 1.0}, std::complex<double>{1.2, -1.0},
                     lab::ValueComparator<std::complex<double>>{});

    const std::string name = reinterpret_cast<const char*>(u8"Иванов \"Иван\" \\ | (#)\n\t");
    const auto name_with_control = name + '\x01' + '\0';
    verify_roundtrip(lab::Student{{3, name_with_control, "2000-02-29"}},
                     lab::Student{{1, "Student", "2000-01-01"}}, lab::ValueComparator<lab::Student>{});
    verify_roundtrip(lab::Teacher{{20, "Teacher B", "1980-01-01"}},
                     lab::Teacher{{10, "Teacher A", "1979-12-31"}}, lab::ValueComparator<lab::Teacher>{});

    lab::AVLTree<CustomValue, CustomCompare> tree;
    tree.insert(CustomValue("#(quoted \"sample\")"));
    tree.insert(CustomValue("!"));
    tree.insert(CustomValue("z"));
    constexpr lab::TextView root_last = "(L)[P]{K}";
    const auto custom = lab::deserialize<CustomValue, CustomCompare>(lab::serialize(tree, root_last), root_last);
    CHECK(custom.size() == 3);
    CHECK(custom.root()->left()->value().text == "!");
    CHECK(custom.root()->right()->value().text == "z");
    CHECK(custom.root()->value().text == "#(quoted \"sample\")");

    CHECK(lab::ValueCodec<std::int64_t>::decode("+12") == 12);
    CHECK_THROWS_AS(lab::ValueCodec<std::int64_t>::decode("12extra"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<std::int64_t>::decode("9223372036854775808"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<double>::decode("nan"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<double>::decode("1e9999"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<double>::decode("+-1"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<double>::encode(std::numeric_limits<double>::infinity()), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<std::complex<double>>::decode("1,2,3"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<std::complex<double>>::decode("1,inf"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<lab::Student>::decode("7|1900-02-29|Student"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<lab::Student>::decode("7|2000-2-29|Student"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<lab::Student>::decode("7|2000-02-29|"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<lab::Teacher>::decode("0|2000-01-01|Teacher"), std::invalid_argument);
    CHECK_THROWS_AS(lab::ValueCodec<lab::Teacher>::decode("5|2000-04-31|Teacher"), std::invalid_argument);
}

// Проверяет отказ при некорректной записи.
void verify_invalid_input() {
    for (const lab::TextView format : {"KLP", "{K}(L)[L]", "{K}{L}[P]", "{K](L)[P]", "{K}(L)[P]X"}) {
        CHECK_THROWS_AS(lab::deserialize<std::int64_t>("#", format), std::invalid_argument);
        CHECK_THROWS_AS(lab::serialize(lab::AVLTree<std::int64_t>{}, format), std::invalid_argument);
    }
    for (const lab::TextView data : {
             "", "##", "{#}(#)[#]", "{8}(#)[#]", "{\"8\"}[#](#)", "{\"8\"}(#)[#]extra",
             "{\"8}(#)[#]", "{\"\\q\"}(#)[#]", "{\"\\x8\"}(#)[#]", "{\"8a\"}(#)[#]",
             "{\"8\"}({\"8\"}(#)[#])[#]", "{\"8\"}({\"3\"}(#)[{\"9\"}(#)[#]])[#]"}) {
        CHECK_THROWS_AS(lab::deserialize<std::int64_t>(data, preorder), std::invalid_argument);
    }
    constexpr lab::TextView duplicate_id = R"raw({"2|1990-01-01|A"}(#)[{"2|1991-01-01|B"}(#)[#]])raw";
    CHECK_THROWS_AS(lab::deserialize<lab::Student>(duplicate_id, preorder, lab::ValueComparator<lab::Student>{}),
                    std::invalid_argument);

    const auto reverse = lab::deserialize<std::int64_t>("{\"8\"}({\"10\"}(#)[#])[{\"3\"}(#)[#]]",
                                                        preorder, std::greater<std::int64_t>{});
    CHECK(reverse.root()->left()->value() == 10);
    CHECK(reverse.root()->right()->value() == 3);

    lab::AVLTree<std::int64_t> retained;
    retained.insert(42);
    CHECK_THROWS_AS(retained = lab::deserialize<std::int64_t>("{\"8\"}(#)[#]trailing", preorder), std::invalid_argument);
    // У корня высоты различаются на один, но левая ветвь несбалансирована.
    constexpr lab::TextView unbalanced =
        R"raw({"4"}({"3"}({"2"}({"1"}(#)[#])[#])[#])[{"6"}({"5"}(#)[#])[#]])raw";
    CHECK_THROWS_AS(retained = lab::deserialize<std::int64_t>(unbalanced, preorder), std::invalid_argument);
    CHECK(retained.root()->value() == 42);
}

// Отклоняет длинную цепочку без переполнения стека и восстанавливает большое AVL-дерево.
void verify_deep_shape() {
    constexpr int depth = 30000;
    // Защита от слишком глубокой рекурсии нужна и до чтения первого ключа.
    CHECK_THROWS_AS(lab::deserialize<std::int64_t>(std::string(depth, '('), "(L)[P]{K}"),
                    std::invalid_argument);
    std::string text;
    for (int value = 0; value < depth; ++value) {
        text += "{\"" + std::to_string(value) + "\"}(#)[";
    }
    const auto prefix_length = text.size();
    text += '#';
    text.append(depth, ']');

    CHECK_THROWS_AS(lab::deserialize<std::int64_t>(text, preorder), std::invalid_argument);
    text.replace(prefix_length, 1, "{\"0\"}(#)[#]");
    CHECK_THROWS_AS(lab::deserialize<std::int64_t>(text, preorder), std::invalid_argument);

    lab::AVLTree<std::int64_t> tree;
    for (int key = 0; key < depth; ++key) tree.insert(key);
    const auto saved = lab::serialize(tree, preorder);
    auto loaded = lab::deserialize<std::int64_t>(saved, preorder);
    CHECK(loaded.size() == depth);
    CHECK(lab::serialize(loaded, preorder) == saved);
    CHECK(lab::test::check_avl(loaded.root()) == tree.height());
    CHECK(loaded.insert(depth));
    CHECK(loaded.erase(0));
    lab::test::check_avl(loaded.root());
}

} // namespace

// Запускает тесты чтения и записи дерева.
int main() {
    return lab::test::run([] {
        verify_all_formats();
        verify_shape_and_formats();
        verify_codecs();
        verify_invalid_input();
        verify_deep_shape();
    });
}
