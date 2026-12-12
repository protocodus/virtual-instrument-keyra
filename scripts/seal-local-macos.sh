#!/usr/bin/env bash
set -euo pipefail

# Repair only ad-hoc signatures in local build products. Distribution
# copies are signed separately by sign-and-package-macos.sh.
bundle="${1:?expected a bundle path}"
if codesign --verify --deep --strict "${bundle}" 2>/dev/null; then
    exit 0
fi
if codesign --display --verbose=2 "${bundle}" 2>&1 | grep -Fx 'Signature=adhoc' >/dev/null; then
    codesign --force --sign - "${bundle}"
    codesign --verify --deep --strict "${bundle}"
fi
