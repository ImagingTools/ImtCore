#!/usr/bin/env bash
# Runs every *Test executable under a binary folder and fails when one of them fails, the Linux twin of Invoke-Tests.ps1.
# Each executable runs one QTest::qExec per test class, so an -o file would keep only the last class.
# The output goes to FIFOs instead, one open per class: the text log is printed, a JUnit report per class goes to the log folder.
# Several executables run at once, as many as there are processors; the log of each one is printed when it ends.
# Usage: run-tests.sh <bin-dir> <log-dir> [parallel]
set -uo pipefail

bin_dir=$1
log_dir=$2
parallel=${3:-$(nproc)}
temp_root=${TMPDIR:-/tmp}/imtcore-tests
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

# Prints the call stack of a crash; the debugger is installed by the first one
print_stack() {
	local test_exe=$1 temp_dir=$2
	(
		flock 9
		command -v gdb > /dev/null || sudo -n apt-get install -y --no-install-recommends gdb > /dev/null
	) 9> "$temp_root/gdb.lock"
	echo "The call stack of the crash:"
	TMPDIR="$temp_dir" timeout 180 gdb -batch -ex run -ex 'backtrace 40' -ex 'info registers' -ex 'frame 3' -ex 'x/60i $pc-220' -ex 'info registers' --args "$test_exe" -silent < /dev/null | tail -n 190
	(
		flock 9
		command -v valgrind > /dev/null || sudo -n apt-get install -y --no-install-recommends valgrind libc6-dbg > /dev/null
	) 9> "$temp_root/gdb.lock"
	TMPDIR="$temp_dir" timeout 600 valgrind --num-callers=25 --track-origins=yes "$test_exe" -silent < /dev/null 2>&1 | head -n 160
}

# Runs one executable; its log goes to <name>.txt, its exit code to <name>.code, written last
run_test() {
	local test_exe=$1 name parts_dir text_fifo xml_fifo text_pid xml_pid code text_log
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

	# Each executable gets its own temp folder: components clean up shared subfolders of the temp folder
	mkdir -p "$temp_root/$name"
	TMPDIR="$temp_root/$name" "$test_exe" -o "$text_fifo,txt" -o "$xml_fifo,junitxml" -maxwarnings 0 > "$parts_dir/console.out" 2>&1
	code=$?

	# A crash says nothing of its place: run once more under the debugger, which prints the stack
	if [ "$code" -ge 128 ]; then
		print_stack "$test_exe" "$temp_root/$name" >> "$parts_dir/console.out" 2>&1
	fi

	printf '%s' "$stop_message" > "$text_fifo"
	printf '%s' "$stop_message" > "$xml_fifo"
	wait "$text_pid" "$xml_pid"

	text_log="$log_dir/$name.txt"
	if compgen -G "$parts_dir/*.txt" > /dev/null; then
		cat "$parts_dir"/*.txt > "$text_log"
	else
		echo "$name wrote no test output" > "$text_log"
	fi
	# Anything written past the test log, such as a crash message
	cat "$parts_dir/console.out" >> "$text_log"
	rm -rf "$parts_dir"
	echo "$code" > "$log_dir/$name.code.tmp"
	mv "$log_dir/$name.code.tmp" "$log_dir/$name.code"
}

# Prints the log of a finished executable and records a failure
report_test() {
	local name=$1 code
	code=$(cat "$log_dir/$name.code")
	rm "$log_dir/$name.code"
	echo "::group::$name ($(( SECONDS - started[$name] )) s)"
	cat "$log_dir/$name.txt"
	echo "::endgroup::"
	if [ "$code" -ne 0 ]; then
		failed+=("$name")
		echo "::error title=$name::$name exited with code $code"
		grep -A1 '^FAIL!' "$log_dir/$name.txt"
	fi
}

failed=()
declare -A started=()
running=()
mapfile -t queue < <(find "$bin_dir" -type f -name '*Test' -perm -u+x | sort)
while [ ${#queue[@]} -gt 0 ] || [ ${#running[@]} -gt 0 ]; do
	while [ ${#queue[@]} -gt 0 ] && [ ${#running[@]} -lt "$parallel" ]; do
		name=$(basename "${queue[0]}")
		started[$name]=$SECONDS
		run_test "${queue[0]}" &
		running+=("$name")
		queue=("${queue[@]:1}")
	done
	still=()
	for name in "${running[@]}"; do
		if [ -f "$log_dir/$name.code" ]; then
			report_test "$name"
		else
			still+=("$name")
		fi
	done
	if [ ${#still[@]} -eq ${#running[@]} ]; then
		sleep 0.2
	fi
	running=("${still[@]}")
done
wait

if [ ${#failed[@]} -gt 0 ]; then
	echo "Failed: ${failed[*]}"
	exit 1
fi
