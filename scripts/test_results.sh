#!/usr/bin/env bash
# Shows the results of the packages the last `colcon test` ran, and exits 1 if any test
# failed or no package was tested. Run it from the workspace root, with ROS loaded, after
# `colcon test`. `scripts/dev test` and CI (.github/workflows/ros.yml) both use it, so a
# laptop and CI judge a test run the same way.
#
# colcon logs the packages a run tested in log/latest_test, one folder per package.
# `colcon test-result` on its own reads every result under build/, so it would also count
# old results of packages this run skipped. An ament_cmake package's results are read from
# its test_results folder only, because CTest's Test.xml beside it lists the same tests
# again, and would count each one twice. A package without that folder, such as a Python
# package, is read whole.
set -uo pipefail

status=0
tested=0
for log in log/latest_test/*/; do
  [ -d "$log" ] || continue
  tested=$((tested + 1))
  package=$(basename "$log")
  results="build/$package/test_results"
  [ -d "$results" ] || results="build/$package"
  echo "$package:"
  colcon test-result --test-result-base "$results" --verbose || status=1
done
if [ "$tested" -eq 0 ]; then
  echo "No packages were tested. Check the package names you gave." >&2
  status=1
fi
exit "$status"
