#!/bin/bash
set -e

echo "=== DomoticsCore Local CI ==="
echo "Date: $(date)"
echo ""

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

ERRORS=0

echo "1. Checking version consistency..."
if python3 tools/check_versions.py --verbose; then
    echo -e "${GREEN}✓ Version check passed${NC}"
else
    echo -e "${RED}✗ Version check failed${NC}"
    ERRORS=$((ERRORS + 1))
fi
echo ""

# No step 2: it globbed tests/unit/test_*_isolated, which matched nothing. The
# components' native suites run in CI's native job and tools/workline-tests.sh.
# The later steps keep their numbers, which their readers and tests know.
echo "3. Checking file sizes (max 800 lines)..."
# Count code lines only (constitution VII): blank lines and lines holding
# nothing but a // comment are not counted.
OVERSIZED=0
while IFS= read -r -d '' file; do
    lines=$(grep -cvE '^[[:space:]]*(//.*)?$' "$file" || true)
    if [ "$lines" -gt 800 ]; then
        echo -e "${RED}✗ $file has $lines code lines (max 800)${NC}"
        OVERSIZED=$((OVERSIZED + 1))
    fi
done < <(find . -type f \( -name "*.h" -o -name "*.cpp" \) -not -path "./.pio/*" -not -path "./*/\.pio/*" -not -path "*/Generated/*" -print0)

if [ "$OVERSIZED" -eq 0 ]; then
    echo -e "${GREEN}✓ All files under 800 lines${NC}"
else
    echo -e "${RED}✗ $OVERSIZED files exceed 800 lines${NC}"
    ERRORS=$((ERRORS + 1))
fi
echo ""

echo "4. Checking for compiler warnings..."
if pio run -e esp32dev 2>&1 | grep -i "warning:" > /dev/null; then
    echo -e "${YELLOW}⚠ Compiler warnings detected${NC}"
else
    echo -e "${GREEN}✓ No compiler warnings${NC}"
fi
echo ""

echo "4b. Checking ESP8266 stack frames (FullStack esp8266dev, -fstack-usage, 1024 B)..."
if [ ! -d DomoticsCore-System/examples/FullStack ]; then
    echo -e "${YELLOW}⚠ DomoticsCore-System/examples/FullStack not found, skipping${NC}"
else
    SU_BUILD=$(mktemp -d)
    if (cd DomoticsCore-System/examples/FullStack && \
        PLATFORMIO_BUILD_DIR="$SU_BUILD" PLATFORMIO_BUILD_FLAGS="-fstack-usage" \
        pio run -e esp8266dev > /dev/null) && \
       python3 tools/check_stack_usage.py --limit 1024 "$SU_BUILD/esp8266dev"; then
        echo -e "${GREEN}✓ ESP8266 stack check ran: any frame over 1024 B is named above, in a warning or as a listed exception, not a failure${NC}"
    else
        echo -e "${RED}✗ ESP8266 FullStack build with -fstack-usage failed${NC}"
        ERRORS=$((ERRORS + 1))
    fi
    rm -rf "$SU_BUILD"
fi
echo ""

echo "5. Building examples (if build_all_examples.sh exists)..."
if [ -f "./build_all_examples.sh" ]; then
    if ./build_all_examples.sh; then
        echo -e "${GREEN}✓ All examples built successfully${NC}"
    else
        echo -e "${RED}✗ Some examples failed to build${NC}"
        ERRORS=$((ERRORS + 1))
    fi
else
    echo -e "${YELLOW}⚠ build_all_examples.sh not found, skipping${NC}"
fi
echo ""

echo "6. Checking each ESP32 image fits its app slot (#507)..."
IMAGES=$(find . -path '*/examples/*/.pio/build/esp32*/firmware.bin' -not -path './node_modules/*' | sort)
if [ -z "$IMAGES" ]; then
    echo -e "${YELLOW}⚠ No ESP32 example image built, skipping${NC}"
elif python3 tools/check_image_size.py $IMAGES; then
    echo -e "${GREEN}✓ Every ESP32 example image fits its app slot${NC}"
else
    echo -e "${RED}✗ An ESP32 image does not fit its app slot, or its table is unreadable${NC}"
    ERRORS=$((ERRORS + 1))
fi
echo ""

echo "==================================="
if [ "$ERRORS" -eq 0 ]; then
    echo -e "${GREEN}=== All checks passed! ===${NC}"
    exit 0
else
    echo -e "${RED}=== $ERRORS check(s) failed ===${NC}"
    exit 1
fi
