#!/usr/bin/env python3
"""Extract the PEM compiled into SourceTxUpdateKey.h."""

from __future__ import annotations

import argparse
import ast
import re
from pathlib import Path


def extract(header: Path) -> str:
    text = header.read_text(encoding="utf-8")
    match = re.search(
        r"#define\s+SOURCETX_UPDATE_PUBLIC_KEY_PEM\s+"
        r"((?:\\\r?\n\s*\"(?:\\.|[^\"\\])*\"\s*)+)",
        text,
    )
    if match is None:
        raise SystemExit(f"Public-key macro not found in {header}")
    literals = re.findall(r'\"(?:\\.|[^\"\\])*\"', match.group(1))
    pem = "".join(ast.literal_eval(literal) for literal in literals)
    if not pem.startswith("-----BEGIN PUBLIC KEY-----\n") or not pem.endswith(
        "-----END PUBLIC KEY-----\n"
    ):
        raise SystemExit(f"Invalid public-key PEM in {header}")
    return pem


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--header",
        type=Path,
        default=Path("include/SourceTxUpdateKey.h"),
    )
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(extract(args.header), encoding="ascii")


if __name__ == "__main__":
    main()
