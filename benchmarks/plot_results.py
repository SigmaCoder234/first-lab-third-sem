"""Render tree_benchmark CSV measurements as a standalone SVG chart."""

import argparse
import csv
from collections import defaultdict, namedtuple
from pathlib import Path
from statistics import median


SERIES = {
    "insert": ("Вставка", "#234f9b"),
    "find": ("Поиск", "#8c461b"),
    "traversal": ("Обход ЛКП", "#1c775f"),
    "erase": ("Удаление", "#a13465"),
}
SUPERSCRIPTS = str.maketrans("-0123456789", "⁻⁰¹²³⁴⁵⁶⁷⁸⁹")
INFINITY = float("inf")

Point = namedtuple("Point", ("size", "operations", "elapsed_ms"))


# Читает CSV и сводит повторные замеры.
def load_results(source: Path) -> dict[str, list[Point]]:
    groups: dict[tuple[str, int, int], list[float]] = defaultdict(list)
    with source.open(encoding="utf-8-sig", newline="") as csv_file:
        rows = csv.DictReader(csv_file)
        required = {"operation", "tree_size", "operations", "elapsed_ms"}
        if not required.issubset(rows.fieldnames or []):
            raise ValueError("CSV must contain operation, tree_size, operations and elapsed_ms")

        for row in rows:
            try:
                operation = row["operation"]
                size = int(row["tree_size"])
                operations = int(row["operations"])
                elapsed_ms = float(row["elapsed_ms"])
                if operation not in SERIES:
                    raise ValueError(f"unknown operation {operation!r}")
                if size <= 0 or operations <= 0 or not (0 <= elapsed_ms < INFINITY):
                    raise ValueError("expected positive counts and finite nonnegative time")
            except (TypeError, ValueError) as error:
                raise ValueError(f"invalid CSV at line {rows.line_num}: {error}") from error
            groups[operation, size, operations].append(elapsed_ms)

    if not groups:
        raise ValueError("CSV contains no measurements")

    results: dict[str, list[Point]] = defaultdict(list)
    for (operation, size, operations), times in sorted(groups.items()):
        points = results[operation]
        if points and points[-1].size == size:
            raise ValueError(f"different batch lengths for {operation} at tree size {size}")
        points.append(Point(size, operations, median(times)))
    return results


# Вычисляет десятичный логарифм для положительных значений шкалы.
def log10(value: float) -> float:
    if not (0 < value < INFINITY):
        raise ValueError("a logarithmic axis requires positive finite values")

    exponent = 0
    while value < 1:
        value *= 10
        exponent -= 1
    while value >= 10:
        value /= 10
        exponent += 1

    # Возведение в квадрат удваивает логарифм. Деление на 10 выделяет
    # следующий двоичный разряд его дробной части.
    fraction = 0.0
    bit = 0.5
    for _ in range(53):
        value *= value
        if value >= 10:
            value /= 10
            fraction += bit
        bit /= 2
    return exponent + fraction


# Округляет значение вверх до целого.
def ceiling(value: float) -> int:
    return -int(-value // 1)


# Переводит значение в координату логарифмической шкалы.
def scale_value(value: float, lower: float, upper: float) -> float:
    origin = log10(lower)
    return (log10(value) - origin) / (log10(upper) - origin)


# Подбирает границы и деления шкалы.
def y_limits(values: list[float]) -> tuple[float, float, list[float]]:
    positive = [value for value in values if value > 0]
    low = int(log10(min(positive, default=1.0)) // 1)
    high = ceiling(log10(max(positive, default=10.0)))
    high = max(low + 1, high)
    step = (high - low + 6) // 7
    ticks = [10.0**exponent for exponent in range(low, high + 1, step)]
    return 10.0**low, 10.0**high, ticks


# Форматирует подпись деления.
def tick_label(value: float) -> str:
    exponent = round(log10(value))
    power = 10.0**exponent
    if abs(value - power) <= 1e-9 * max(value, power) and abs(exponent) > 2:
        return "10" + str(exponent).translate(SUPERSCRIPTS)
    return f"{value:g}".replace(".", ",")


# Рисует одну область графика.
def panel(
    left: int,
    results: dict[str, list[Point]],
    sizes: list[int],
    title: str,
    units: str,
    per_operation: bool = False,
) -> list[str]:
    # Выравниваем графики и используем общую шкалу размеров.
    top, width, height = 165, 470, 307
    right, bottom = left + width, top + height
    x_low, x_high = float(sizes[0]), float(sizes[-1])
    if x_low == x_high:
        x_low /= 2
        x_high *= 2

    # Возвращает время серии или одной операции.
    def time_value(point: Point) -> float:
        if per_operation:
            return point.elapsed_ms * 1_000_000 / point.operations
        return point.elapsed_ms

    values = [time_value(point) for points in results.values() for point in points]
    y_low, y_high, y_ticks = y_limits(values)
    x_ticks = sizes
    positions = [scale_value(size, x_low, x_high) for size in sizes]
    crowded = any(right - left < 0.13 for left, right in zip(positions, positions[1:]))
    if len(sizes) > 6 or crowded:
        first_power = ceiling(log10(x_low))
        last_power = int(log10(x_high) // 1)
        x_ticks = [10**power for power in range(first_power, last_power + 1)]
        if len(x_ticks) < 2:
            x_ticks = [sizes[0], sizes[-1]]

    svg = [
        f'<text font-size="19" font-weight="bold" x="{left}" y="122">{title}</text>',
        f'<text font-size="14" fill="#46566b" x="{left}" y="149">{units}</text>',
        f'<text font-size="14" fill="#46566b" x="{(left + right) / 2}" y="526" '
        'text-anchor="middle">Число узлов</text>',
    ]
    for tick in y_ticks:
        y = bottom - scale_value(tick, y_low, y_high) * height
        svg.append(f'<path fill="none" stroke="#dbe1e9" d="M {left} {y:.2f} H {right}"/>')
        svg.append(
            f'<text font-size="13" fill="#46566b" x="{left - 12}" y="{y + 4:.2f}" '
            f'text-anchor="end">{tick_label(tick)}</text>'
        )
    for tick in x_ticks:
        x = left + scale_value(tick, x_low, x_high) * width
        svg.append(f'<path fill="none" stroke="#dbe1e9" d="M {x:.2f} {top} V {bottom}"/>')
        svg.append(
            f'<text font-size="13" fill="#46566b" x="{x:.2f}" y="{bottom + 25}" '
            f'text-anchor="middle">{tick_label(tick)}</text>'
        )
    svg.append(
        f'<path fill="none" stroke="#526377" stroke-width="1.2" '
        f'd="M {left} {top} V {bottom} H {right}"/>'
    )

    for operation, points in results.items():
        label, color = SERIES[operation]
        coordinates = []
        for point in points:
            x = left + scale_value(point.size, x_low, x_high) * width
            elapsed = time_value(point)
            y = bottom - scale_value(max(y_low, elapsed), y_low, y_high) * height
            coordinates.append((x, y, elapsed, point))
        polyline = " ".join(f"{x:.2f},{y:.2f}" for x, y, _, _ in coordinates)
        svg.append(
            f'<polyline points="{polyline}" fill="none" '
            f'stroke="{color}" stroke-width="2.6"/>'
        )
        for x, y, elapsed, point in coordinates:
            nodes = f"{point.size:,}".replace(",", " ")
            operations = f"{point.operations:,}".replace(",", " ")
            svg.append(
                f'<circle cx="{x:.2f}" cy="{y:.2f}" r="5" fill="{color}" '
                'stroke="white" stroke-width="1.5">'
                f"<title>{label}, {nodes} узлов, {operations} операций, "
                f"{elapsed:.6g} {units}</title></circle>"
            )
    return svg


# Собирает графики и легенду в SVG.
def render_svg(results: dict[str, list[Point]]) -> str:
    sizes = sorted({point.size for points in results.values() for point in points})
    ordered = {operation: results[operation] for operation in SERIES if operation in results}
    samples = {operation: ordered[operation] for operation in ("find", "erase")
               if operation in ordered}
    subtitle = "Порядок вставки по медианам · обе оси логарифмические"
    footer = "Вставка и обход охватывают все узлы. Поиск и удаление выполняются на выборке ключей."
    if any(point.elapsed_ms == 0 for points in results.values() for point in points):
        footer += " Нулевые замеры показаны на нижней границе."

    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="632" viewBox="0 0 1200 632" '
        'font-family="Segoe UI, Arial, sans-serif" fill="#162338" '
        'role="img" aria-labelledby="title description">',
        '<title id="title">Время операций бинарного дерева поиска</title>',
        '<desc id="description">Полное время серий и время одной операции поиска и удаления '
        'в зависимости от числа узлов бинарного дерева поиска.</desc>',
        '<rect width="1200" height="632" fill="white"/>',
        '<text font-size="30" font-weight="bold" x="56" y="53">'
        'Время операций бинарного дерева поиска</text>',
        f'<text font-size="14" fill="#46566b" x="56" y="79">{subtitle}</text>',
    ]
    svg.extend(panel(90, ordered, sizes, "Время всей серии", "мс"))
    svg.extend(panel(664, samples, sizes, "Время поиска и удаления одного ключа", "нс",
                     per_operation=True))

    for index, operation in enumerate(ordered):
        label, color = SERIES[operation]
        x = 90 + index * 190
        svg.append(f'<path fill="none" d="M {x} 563 h27" stroke="{color}" stroke-width="2.6"/>')
        svg.append(f'<circle cx="{x + 13.5}" cy="563" r="4" fill="{color}"/>')
        svg.append(f'<text font-size="15" x="{x + 36}" y="568">{label}</text>')

    svg.extend([f'<text font-size="14" fill="#46566b" x="56" y="607">{footer}</text>', "</svg>"])
    return "\n".join(svg) + "\n"


# Читает аргументы и сохраняет график.
def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path, help="CSV produced by tree_benchmark")
    parser.add_argument("--output", type=Path, help="SVG path (defaults to the CSV path with .svg)")
    args = parser.parse_args()
    output = args.output or args.csv.with_suffix(".svg")
    try:
        if output.resolve() == args.csv.resolve():
            raise ValueError("CSV and SVG paths must be different")
        output.write_text(render_svg(load_results(args.csv)), encoding="utf-8")
    except (OSError, ValueError) as error:
        parser.exit(1, f"Could not plot benchmark results: {error}\n")


if __name__ == "__main__":
    main()
