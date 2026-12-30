"""Reads the power log from the device (/deckos/power-log.csv, written every 5 minutes by DeckOS/power_monitor.h) and says how fast
the battery drained, per stretch on battery, and what the device was doing during it.

Usage:  py -3 -I ralph/tools/power_report.py power-log.csv [more.csv ...] [--capacity-mah 1750] [--min-hours 0.5]

A "stretch" is a run of rows with the battery voltage not rising and no reboot in between (the charging flag is not reliable on
USB, so a rising voltage is what marks charging; those rows are reported as one "charging or on USB" line). The drain rate is a straight-line fit through the rows, so a few quantised percent
steps don't matter. Hours left = percent now / percent per hour. The mAh figure is only the percent rate times the pack size.
"""
import csv
import sys


def read_rows(path):
    rows = []
    with open(path, newline='', encoding='utf-8') as handle:
        for record in csv.DictReader(handle):
            try:
                rows.append({
                    'uptime': int(record['uptime_s']), 'clock': record['clock'], 'mv': int(record['battery_mv']),
                    'percent': int(record['percent']), 'display': record['display'], 'screen': record['screen'],
                    'cpu': int(record['cpu_mhz']), 'busy0': int(record['busy_core0']), 'busy1': int(record['busy_core1']), 'wifi_ps': record['wifi_ps'],
                    'top_task': record.get('top_task', '-:0').rsplit(':', 1)[0], 'top_percent': int(record.get('top_task', '-:0').rsplit(':', 1)[-1] or 0),
                    'wifi': int(record['wifi']), 'fps': int(record['frames_per_s']), 'event': record.get('event', ''),
                })
            except (KeyError, ValueError):
                continue   # a damaged or older-format line
    return rows


def split_into_stretches(rows, voltage_rise_mv=15):
    """Runs of rows of one kind: "battery" (voltage flat or falling) or "charging" (voltage rising by more than the noise).
    A reboot (uptime goes back) always starts a new run."""
    stretches, current, current_kind = [], [], None
    for row in rows:
        kind = current_kind or 'battery'
        rebooted = False
        if current:
            rebooted = row['uptime'] < current[-1]['uptime']
            rise = row['mv'] - current[-1]['mv']
            if rise > voltage_rise_mv:
                kind = 'charging'
            elif current_kind == 'charging' and rise >= 0:
                kind = 'charging'   # still on the charger (the voltage levels off at the top)
            else:
                kind = 'battery'
        if current and (rebooted or kind != current_kind):
            stretches.append((current_kind, current))
            current = []
        current_kind = kind
        current.append(row)
    if current:
        stretches.append((current_kind, current))
    return stretches


def fit_slope(points):
    """Least-squares slope of y against x (x in hours). None if it can't be fitted."""
    count = len(points)
    if count < 2:
        return None
    mean_x = sum(x for x, _ in points) / count
    mean_y = sum(y for _, y in points) / count
    spread = sum((x - mean_x) ** 2 for x, _ in points)
    if spread == 0:
        return None
    return sum((x - mean_x) * (y - mean_y) for x, y in points) / spread


def most_common(values):
    counts = {}
    for value in values:
        counts[value] = counts.get(value, 0) + 1
    return max(counts, key=counts.get) if counts else '-'


TEST_STEP_NAMES = ('base', 'psmin', 'cpu80', 'wifioff', 'wifi40')


def test_step_runs(stretch):
    """The runs of rows made by `deckos:power test`: [(name, rows)], in time order. A run's rows are the ones carrying that step's
    name in the event column (the first row is written at the moment of the change)."""
    runs = []
    for row in stretch:
        name = row['event']
        if name in TEST_STEP_NAMES:
            if runs and runs[-1][0] == name and runs[-1][2] == row['uptime'] - 0 or (runs and runs[-1][0] == name and not runs[-1][3]):
                runs[-1][1].append(row)
            else:
                runs.append([name, [row], row['uptime'], False])
        elif name == 'test-end' and runs:
            runs[-1][1].append(row)   # the closing row still belongs to the last step's time span
            runs[-1][3] = True
        elif runs and not name:
            runs[-1][1].append(row)   # ordinary rows inside a step carry the step name too, so this is only a safety net
    return [(name, rows) for name, rows, _, _ in runs]


def describe_test(stretch):
    runs = test_step_runs(stretch)
    if len(runs) < 3:
        return None
    lines = ["    power test (each state against the baseline runs around it; the battery's own voltage, so a long run beats a short one):"]
    drain = {}
    for index, (name, rows) in enumerate(runs):
        start = rows[0]['uptime']
        hours = (rows[-1]['uptime'] - start) / 3600.0
        slope = fit_slope([((row['uptime'] - start) / 3600.0, row['mv']) for row in rows]) if hours > 0 else None
        drain.setdefault(name, []).append(-slope if slope is not None else None)
        shown = f"{-slope:5.0f} mV/h" if slope is not None else "      n/a   "
        lines.append(f"      {index + 1}. {name:8s} {hours * 60:4.0f} min  {shown}  (cpu {rows[-1]['cpu']} MHz, wifi power save {rows[-1]['wifi_ps']}, wifi {'up' if rows[-1]['wifi'] else 'off'}, temp trend n/a)")
    baseline = [value for value in drain.get('base', []) if value is not None]
    if baseline:
        mean_base = sum(baseline) / len(baseline)
        lines.append(f"      baseline average {mean_base:.0f} mV/h; each state against it:")
        for name in TEST_STEP_NAMES[1:]:
            values = [value for value in drain.get(name, []) if value is not None]
            if values and mean_base > 0:
                lines.append(f"        {name:8s} {sum(values) / len(values):5.0f} mV/h = {100 * sum(values) / len(values) / mean_base:3.0f}% of the baseline drain")
    return "\n".join(lines)


def describe_tour(stretch):
    """`deckos:power tour`: one line per app, from the rows tagged tour:<letter>."""
    order, groups = [], {}
    for row in stretch:
        if row['event'].startswith('tour:'):
            letter = row['event'][5:]
            if letter not in groups:
                order.append(letter)
                groups[letter] = []
            groups[letter].append(row)
    if not groups:
        return None
    lines = ["    app tour (each app left alone; averages over the rows with the display OFF, else all rows):",
             "      key  screen         rows  off%  core0 core1  fps  top task (share of a core)   wifi power save   mV change"]
    summary = []
    for letter in order:
        rows = groups[letter]
        quiet = [row for row in rows if row['display'] == 'OFF'] or rows
        busy0 = sum(max(row['busy0'], 0) for row in quiet) / len(quiet)
        busy1 = sum(max(row['busy1'], 0) for row in quiet) / len(quiet)
        fps = sum(row['fps'] for row in quiet) / len(quiet)
        top = most_common(row['top_task'] for row in quiet)
        top_share = sum(row['top_percent'] for row in quiet if row['top_task'] == top) / max(1, sum(1 for row in quiet if row['top_task'] == top))
        off_share = 100 * sum(1 for row in rows if row['display'] == 'OFF') // len(rows)
        change = rows[-1]['mv'] - rows[0]['mv']
        screen = most_common(row['screen'] for row in rows)[:13]
        lines.append(f"      {letter:3s}  {screen:13s} {len(rows):4d}  {off_share:3d}%  {busy0:4.0f}% {busy1:4.0f}% {fps:4.0f}  {top[:12]:12s} {top_share:4.0f}%        {most_common(row['wifi_ps'] for row in rows):5s}             {change:+5d}")
        summary.append((busy0 + busy1, letter, screen))
    summary.sort(reverse=True)
    lines.append("      busiest while idle: " + ", ".join(f"{name.strip()} ({total:.0f}%)" for total, _, name in summary[:5]))
    return "\n".join(lines)


def describe(stretch, capacity_mah, min_hours):
    start = stretch[0]['uptime']
    hours = (stretch[-1]['uptime'] - start) / 3600.0
    line = f"{stretch[0]['clock']} -> {stretch[-1]['clock']}  ({hours:.1f} h, {len(stretch)} rows)"
    if hours < min_hours:
        return line + "  too short to tell"
    per_hour_mv = fit_slope([((row['uptime'] - start) / 3600.0, row['mv']) for row in stretch])
    per_hour_percent = fit_slope([((row['uptime'] - start) / 3600.0, row['percent']) for row in stretch])
    parts = [line, f"    battery {stretch[0]['percent']}% ({stretch[0]['mv']} mV) -> {stretch[-1]['percent']}% ({stretch[-1]['mv']} mV)"]
    if per_hour_percent is not None and per_hour_percent < -0.05:
        rate = -per_hour_percent
        parts.append(f"    drain {rate:.1f} %/h  (~{rate / 100 * capacity_mah:.0f} mA average), "
                     f"{-per_hour_mv:.0f} mV/h, about {stretch[-1]['percent'] / rate:.0f} h left from here, {100 / rate:.0f} h from full")
    elif per_hour_mv is not None and per_hour_mv < -3:
        parts.append(f"    slow drain: {-per_hour_mv:.0f} mV/h, but the percent figure barely moved (need a longer run to turn that into hours)")
    else:
        parts.append("    no measurable drain (on USB, or too flat to tell)")
    display = {name: sum(1 for row in stretch if row['display'] == name) * 100 // len(stretch) for name in ('ON', 'DIM', 'OFF')}
    parts.append(f"    display on {display['ON']}% / dim {display['DIM']}% / off {display['OFF']}% of the rows; "
                 f"cpu {most_common(row['cpu'] for row in stretch)} MHz, wifi power save {most_common(row['wifi_ps'] for row in stretch)}, "
                 f"wifi up {sum(row['wifi'] for row in stretch) * 100 // len(stretch)}%, "
                 f"loop {sum(row['fps'] for row in stretch) // len(stretch)} fps, busiest screen {most_common(row['screen'] for row in stretch)}")
    test = describe_test(stretch)
    if test:
        parts.append(test)
    tour = describe_tour(stretch)
    if tour:
        parts.append(tour)
    return "\n".join(parts)


def main(argv):
    capacity_mah, min_hours, paths = 1750, 0.5, []
    index = 1
    while index < len(argv):
        if argv[index] == '--capacity-mah':
            capacity_mah = float(argv[index + 1]); index += 2
        elif argv[index] == '--min-hours':
            min_hours = float(argv[index + 1]); index += 2
        else:
            paths.append(argv[index]); index += 1
    if not paths:
        print(__doc__)
        return 2
    rows = []
    for path in paths:
        rows.extend(read_rows(path))
    if not rows:
        print("No usable rows.")
        return 1
    for kind, stretch in split_into_stretches(rows):
        if kind == 'charging':
            print(f"{stretch[0]['clock']} -> {stretch[-1]['clock']}  charging or on USB ({stretch[0]['percent']}% -> {stretch[-1]['percent']}%)")
        else:
            print(describe(stretch, capacity_mah, min_hours))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
