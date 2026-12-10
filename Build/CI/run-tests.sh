#!/usr/bin/env bash
# Runs every *Test executable under a binary folder and fails when one of them fails, the Linux twin of Invoke-Tests.ps1.
# Each executable runs one QTest::qExec per test class, so an -o file would keep only the last class.
# The output goes to FIFOs instead, one open per class: the text log is printed, a JUnit report per class goes to the log folder.
# Usage: run-tests.sh <bin-dir> <log-dir>
set -uo pipefail

bin_dir=$1
log_dir=$2
stop_message='<stop-collector>'

export QT_QPA_PLATFORM=offscreen

rm -rf "$log_dir"
mkdir -p "$log_dir"

# Writes what each writer of the FIFO sends to its own file, until the stop message arrives
collect() {
	local fifo=$1 pattern=$2 index=0 text
	while :; do
		text=$(cat "$fifo"; printf x)
		text=${text%x}
		if [ "$text" = "$stop_message" ]; then
			break
		fi
		if [ -z "$text" ]; then
			continue
		fi
		index=$((index + 1))
		printf '%s' "$text" > "$(printf "$pattern" "$index")"
	done
}

failed=()
while IFS= read -r test_exe; do
	name=$(basename "$test_exe")
	parts_dir="$log_dir/$name.parts"
	mkdir -p "$parts_dir"
	text_fifo="$parts_dir/text.fifo"
	xml_fifo="$parts_dir/xml.fifo"
	mkfifo "$text_fifo" "$xml_fifo"
	collect "$text_fifo" "$parts_dir/%03d.txt" &
	text_pid=$!
	collect "$xml_fifo" "$log_dir/$name.%03d.xml" &
	xml_pid=$!

	"$test_exe" -o "$text_fifo,txt" -o "$xml_fifo,junitxml" -maxwarnings 0
	code=$?

	printf '%s' "$stop_message" > "$text_fifo"
	printf '%s' "$stop_message" > "$xml_fifo"
	wait "$text_pid" "$xml_pid"

	text_log="$log_dir/$name.txt"
	if compgen -G "$parts_dir/*.txt" > /dev/null; then
		cat "$parts_dir"/*.txt > "$text_log"
	else
		echo "$name wrote no test output" > "$text_log"
	fi
	rm -rf "$parts_dir"

	echo "::group::$name"
	cat "$text_log"
	echo "::endgroup::"

	if [ "$code" -ne 0 ]; then
		failed+=("$name")
		echo "::error title=$name::$name exited with code $code"
		grep -A1 '^FAIL!' "$text_log"
	fi
done < <(find "$bin_dir" -type f -name '*Test' -perm -u+x | sort)

if [ ${#failed[@]} -gt 0 ]; then
	echo "Failed: ${failed[*]}"
	exit 1
fi
