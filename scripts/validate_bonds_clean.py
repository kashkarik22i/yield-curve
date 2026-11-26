#!/usr/bin/env python3
"""Validate the structure and consistency of data/raw/bonds_clean.csv."""

from __future__ import annotations

import argparse
import csv
import re
import sys
from calendar import monthrange
from datetime import date, datetime
from pathlib import Path

EXPECTED_COLUMNS = (
    "ISIN",
    "COUPON",
    "YTM",
    "TIME LEFT",
    "MATURITY",
    "ISSUED",
    "ISSUER COUNTRY",
    "RATE",
)
PERCENT_RE = re.compile(r"^(?P<value>\d+(?:\.\d+)?)%$")
TIME_LEFT_RE = re.compile(r"^(?:(?P<years>\d+)y(?:\s+)?){0,1}(?:(?P<months>\d+)m)?$")


def parse_percent(value: str, column: str, line_number: int) -> float:
    match = PERCENT_RE.fullmatch(value.strip())
    if not match:
        raise ValueError(f"line {line_number}: {column} is not a percentage: {value!r}")
    return float(match.group("value"))


def parse_time_left(value: str, line_number: int) -> tuple[int, int]:
    match = TIME_LEFT_RE.fullmatch(value.strip())
    if not match or (match.group("years") is None and match.group("months") is None):
        raise ValueError(f"line {line_number}: invalid TIME LEFT: {value!r}")
    return int(match.group("years") or 0), int(match.group("months") or 0)


def add_months(value: date, months: int) -> date:
    month_index = value.year * 12 + value.month - 1 + months
    year, month_index = divmod(month_index, 12)
    month = month_index + 1
    day = min(value.day, monthrange(year, month)[1])
    return date(year, month, day)


def validate(path: Path, as_of: date, tolerance_days: int) -> tuple[int, int, list[str]]:
    errors: list[str] = []
    rows = 0

    try:
        handle = path.open("r", encoding="utf-8-sig", newline="")
    except OSError as error:
        return 0, 1, [f"cannot open {path}: {error}"]

    with handle:
        reader = csv.reader(handle, strict=True)
        try:
            header = next(reader)
        except StopIteration:
            return 0, 1, ["CSV is empty"]
        except csv.Error as error:
            return 0, 1, [f"invalid CSV header: {error}"]

        if tuple(header) != EXPECTED_COLUMNS:
            errors.append(
                f"header mismatch: expected {EXPECTED_COLUMNS}, got {tuple(header)}"
            )

        seen_isins: set[str] = set()
        line_number = 1
        while True:
            line_number += 1
            try:
                row = next(reader)
            except StopIteration:
                break
            except csv.Error as error:
                errors.append(f"line {line_number}: invalid CSV: {error}")
                break
            rows += 1
            if not row:
                errors.append(f"line {line_number}: blank row")
                continue
            if len(row) != len(EXPECTED_COLUMNS):
                errors.append(
                    f"line {line_number}: expected {len(EXPECTED_COLUMNS)} columns, "
                    f"got {len(row)}"
                )
                continue

            isin, coupon, ytm, time_left, maturity, issued, country, rate = row
            if not isin.strip():
                errors.append(f"line {line_number}: ISIN is empty")
            elif isin in seen_isins:
                errors.append(f"line {line_number}: duplicate ISIN {isin}")
            seen_isins.add(isin)
            if not re.fullmatch(r"[A-Z0-9]{12}", isin):
                errors.append(f"line {line_number}: invalid ISIN: {isin!r}")
            try:
                coupon_value = parse_percent(coupon, "COUPON", line_number)
                parse_percent(ytm, "YTM", line_number)
                years, months = parse_time_left(time_left, line_number)
                maturity_date = datetime.strptime(maturity, "%d %b %Y").date()
                issued_date = date.fromisoformat(issued)
            except ValueError as error:
                errors.append(str(error))
                continue

            if rate.casefold() == "zero coupon" and coupon_value != 0:
                errors.append(
                    f"line {line_number}: zero coupon has non-zero COUPON {coupon!r}"
                )
            if rate.casefold() not in {"zero coupon", "fixed"}:
                errors.append(f"line {line_number}: unsupported RATE {rate!r}")
            if len(country) != 2 or not country.isalpha() or country != country.upper():
                errors.append(f"line {line_number}: invalid issuer country {country!r}")
            if issued_date > maturity_date:
                errors.append(
                    f"line {line_number}: ISSUED {issued} is after MATURITY {maturity}"
                )

            expected_maturity = add_months(as_of, years * 12 + months)
            difference = abs((maturity_date - expected_maturity).days)
            if difference > tolerance_days:
                errors.append(
                    f"line {line_number}: TIME LEFT {time_left!r} from {as_of} "
                    f"does not match MATURITY {maturity!r} "
                    f"(difference {difference} days)"
                )

    return rows, len(errors), errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "path",
        nargs="?",
        type=Path,
        default=Path("data/raw/bonds_clean.csv"),
        help="CSV file to validate (default: data/raw/bonds_clean.csv)",
    )
    parser.add_argument(
        "--as-of",
        type=date.fromisoformat,
        default=date.today(),
        metavar="YYYY-MM-DD",
        help="date from which TIME LEFT is measured (default: today)",
    )
    parser.add_argument(
        "--tolerance-days",
        type=int,
        default=31,
        help="maximum allowed date difference for TIME LEFT (default: 31)",
    )
    args = parser.parse_args()
    if args.tolerance_days < 0:
        parser.error("--tolerance-days must be non-negative")

    rows, error_count, messages = validate(args.path, args.as_of, args.tolerance_days)
    for message in messages:
        print(f"ERROR: {message}", file=sys.stderr)
    if error_count:
        print(
            f"INVALID: {args.path} ({rows} data rows, {error_count} error(s); "
            f"TIME LEFT checked from {args.as_of})"
        )
        return 1
    print(
        f"VALID: {args.path} ({rows} data rows; "
        f"TIME LEFT checked from {args.as_of})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
