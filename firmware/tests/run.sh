#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_ownership.cpp -o "$tmp/ownership"
"$tmp/ownership"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_field_paths.cpp -o "$tmp/field_paths"
"$tmp/field_paths"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_field_archive.cpp -o "$tmp/field_archive"
"$tmp/field_archive"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_field_admin_policy.cpp -o "$tmp/field_admin_policy"
"$tmp/field_admin_policy"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_maintenance.cpp -o "$tmp/maintenance"
"$tmp/maintenance"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_interlock_record.cpp -o "$tmp/interlock_record"
"$tmp/interlock_record"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_device_policy.cpp -o "$tmp/device_policy"
"$tmp/device_policy"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_network_policy.cpp -o "$tmp/network_policy"
"$tmp/network_policy"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_secure_sta_record.cpp -o "$tmp/secure_sta_record"
"$tmp/secure_sta_record"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_admin_session.cpp -o "$tmp/admin_session"
"$tmp/admin_session"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_ota_upload_policy.cpp -o "$tmp/ota_upload_policy"
"$tmp/ota_upload_policy"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_ota_boot_record.cpp -o "$tmp/ota_boot_record"
"$tmp/ota_boot_record"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_c3_access_policy.cpp -o "$tmp/c3_access_policy"
"$tmp/c3_access_policy"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_c3_config_record.cpp -o "$tmp/c3_config_record"
"$tmp/c3_config_record"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Itests/c3_nvs_mock -Imain tests/test_c3_config_store.cpp -o "$tmp/c3_config_store"
"$tmp/c3_config_store"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_c3_smb_record.cpp -o "$tmp/c3_smb_record"
"$tmp/c3_smb_record"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_c3_http_session.cpp -o "$tmp/c3_http_session"
"$tmp/c3_http_session"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_c3_network_policy.cpp -o "$tmp/c3_network_policy"
"$tmp/c3_network_policy"
python3 tests/test_secure_admin_page.py
python3 tests/test_operator_ui.py
python3 tests/test_c3_operator_ui.py
python3 tests/test_recovery_scenarios.py
python3 tests/test_ota_layout.py
python3 tools/build_field_report.py "$tmp/field.html"
python3 tools/build_field_report.py "$tmp/field_report_generated.h"
grep -q "field-load" "$tmp/field.html"
grep -q "field_report_gzip" "$tmp/field_report_generated.h"
python3 tools/build_field_report.py "$tmp/aligned.html" --preview
cmp "$tmp/aligned.html" ../docs/mockups/smart-usb-manager-aligned.html
python3 tests/test_aligned_mockup.py "$tmp/aligned.html" "$tmp/field.html"
