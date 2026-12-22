if(NOT DEFINED CLI OR NOT EXISTS "${CLI}")
    message(FATAL_ERROR "Pass the path to the CLI executable with -DCLI.")
endif()

# Запускает консоль с подготовленным вводом.
function(run_cli input output)
    string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef suffix)
    set(input_file "${CMAKE_CURRENT_BINARY_DIR}/cli-smoke-${suffix}.txt")
    file(WRITE "${input_file}" "${input}")
    execute_process(
        COMMAND "${CLI}"
        INPUT_FILE "${input_file}"
        OUTPUT_VARIABLE transcript
        ERROR_VARIABLE errors
        RESULT_VARIABLE status
        ENCODING UTF-8
        TIMEOUT 10
    )
    file(REMOVE "${input_file}")
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "CLI exited with ${status}: ${errors}\n${transcript}")
    endif()
    set(${output} "${transcript}" PARENT_SCOPE)
endfunction()

# Проверяет, что вывод содержит ожидаемый текст.
function(expect_output transcript expected)
    string(FIND "${transcript}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Expected CLI output: ${expected}\n${transcript}")
    endif()
endfunction()

run_cli([=[1
1
8
1
3
1
10
1
8
2
3
9
7
3
8
10
2
1
11
4
10
12
13
3
14
{К}(Л)[П]
{"3"}(#)[#]
15
{К}(Л)[П]
4
16
{К}(Л)[П]
{"8"}({"3"}(#)[#])[{"10"}(#)[#]]
16
{К}(Л)[П]
{"8"}({"9"}(#)[#])[#]
12
1
9223372036854775808
3
8
6
0
]=] integer_session)
# Проверяем, что каждый пункт трёх меню занимает отдельную строку.
expect_output("${integer_session}" [=[Тип значений
 1  Целые
 2  Вещественные
 3  Комплексные
 4  Студенты
 5  Преподаватели
 0  Выход
]=])
expect_output("${integer_session}" [=[Команды дерева
 1  Добавить узел
 2  Найти узел
 3  Удалить узел
 4  Очистить дерево
 5  Сгенерировать значения
 6  Показать высоту и баланс корня
 7  Выполнить обход
 8  Выполнить прошитый ЛКП
 9  Показать форму
10  Преобразовать (map)
11  Отобрать по интервалу (where)
12  Свернуть (reduce)
13  Извлечь поддерево
14  Проверить вхождение поддерева
15  Сохранить дерево в строку
16  Загрузить дерево из строки
17  Показать меню
 0  Выйти
]=])
expect_output("${integer_session}" [=[Порядок обхода
 1  КЛП
 2  КПЛ
 3  ЛКП
 4  ЛПК
 5  ПЛК
 6  ПКЛ
]=])
foreach(expected IN ITEMS
    "Узел добавлен. Размер = 3"
    "Ключ уже существует. Размер = 3"
    "Найдено = 3"
    "Корень: 8"
    "Л: 3"
    "П: 10"
    "\nЛКП = 3, 8, 10"
    "Прошитый ЛКП = 3, 8, 10"
    "map = 7, 17, 21"
    "where = 8, 10"
    "reduce = 21"
    "Поддерево = 3"
    "Образец входит в дерево."
    [=[{"8"}({"3"}(#)[#])[{"10"}(#)[#]]]=]
    "Дерево очищено. Размер = 0"
    "Дерево загружено. Размер = 3"
    "Ошибка ввода"
    "Узел удалён. Размер = 2"
    "Высота = 2"
    "Баланс корня = 1"
)
    expect_output("${integer_session}" "${expected}")
endforeach()
string(REGEX MATCHALL "reduce = 21" sums "${integer_session}")
list(LENGTH sums sum_count)
if(NOT sum_count EQUAL 2)
    message(FATAL_ERROR "An invalid load changed the current tree.\n${integer_session}")
endif()

# Двойной поворот при вставке и отказ при загрузке несбалансированной цепочки.
run_cli([=[1
6
1
30
1
10
1
20
6
16
{К}(Л)[П]
{"1"}(#)[{"2"}(#)[{"3"}(#)[#]]]
9
0
]=] rotations)
expect_output("${rotations}" "Высота = 0")
expect_output("${rotations}" "Высота = 2\nБаланс корня = 0")
expect_output("${rotations}" "Нарушен баланс AVL-дерева.")
expect_output("${rotations}" "Корень: 20\n  Л: 10\n  П: 30")

run_cli([=[1
5
5
42
9
9
7
3
]=] duplicate_generation)
expect_output("${duplicate_generation}" "Попыток = 5, seed = 42, диапазон [9; 9]")
expect_output("${duplicate_generation}" "Добавлено = 1, дубликатов = 4. Размер = 1")
expect_output("${duplicate_generation}" "ЛКП = 9")

set(generate_session [=[1
5
25
42
-1000
1000
7
3
]=])
run_cli("${generate_session}" first_generation)
run_cli("${generate_session}" second_generation)
if(NOT first_generation STREQUAL second_generation)
    message(FATAL_ERROR "Generation was not reproducible with the same seed.")
endif()
string(REPLACE "\n42\n" "\n43\n" other_seed "${generate_session}")
run_cli("${other_seed}" different_generation)
string(REGEX MATCH "\nЛКП = [^\n]+" first_values "${first_generation}")
string(REGEX MATCH "\nЛКП = [^\n]+" different_values "${different_generation}")
if(first_values STREQUAL different_values)
    message(FATAL_ERROR "The seed did not affect the generated values.")
endif()

# Проверяем завершение программы при обрыве ввода записи о человеке.
run_cli([=[4
1
17
Анна Иванова
2005-07-26
2
17
1
18
Мария Смирнова
2006-08-12|лишние символы в дате
2
18
1
19
]=] student_session)
expect_output("${student_session}" "Найдено = 17 | Анна Иванова | 2005-07-26")
expect_output("${student_session}" "Ошибка ввода")
expect_output("${student_session}" "Ключ не найден.")

run_cli([=[4
16
{К}(Л)[П]
{"21|2005-07-26|Имя\x1B[31m"}(#)[#]
2
21
0
]=] escaped_name)
expect_output("${escaped_name}" [=[Найдено = 21 | "Имя\x1B[31m" | 2005-07-26]=])
string(ASCII 27 escape_byte)
string(FIND "${escaped_name}" "${escape_byte}" escape_position)
if(NOT escape_position EQUAL -1)
    message(FATAL_ERROR "The console printed a raw escape byte from a restored name.")
endif()

run_cli([=[2
1
nan
1
1.5
2
1.5
]=] real_session)
expect_output("${real_session}" "Ошибка ввода")
expect_output("${real_session}" "Найдено = 1.5")

run_cli([=[3
1
2
3
1
2
-3
7
3
12
]=] complex_session)
expect_output("${complex_session}" "ЛКП = (2, -3), (2, 3)")
expect_output("${complex_session}" "reduce = (4, 0)")

run_cli([=[5
5
1
0
2
1
12
]=] teacher_session)
expect_output("${teacher_session}" "Найдено = 1 | Учебный преподаватель 1 | 1980-01-01")
expect_output("${teacher_session}" "reduce (число записей) = 1")

run_cli([=[1
1
9223372036854775807
10
2
0
1
1
12
7
3
0
]=] overflow_session)
expect_output("${overflow_session}" "Ошибка ввода")
expect_output("${overflow_session}" "ЛКП = 1, 9223372036854775807")
string(REGEX MATCHALL "Ошибка ввода" overflow_errors "${overflow_session}")
list(LENGTH overflow_errors overflow_count)
if(NOT overflow_count EQUAL 2)
    message(FATAL_ERROR "Expected map and reduce to reject integer overflow.\n${overflow_session}")
endif()
