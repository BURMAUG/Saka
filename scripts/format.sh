#!/bin/sh
# Format the C sources.
#
# Runs clang-format, then puts exactly two blank lines before every function
# definition, which clang-format cannot do on its own.
#
#     scripts/format.sh            format every C file in the repository
#     scripts/format.sh --check    change nothing; exit 1 if a file would change
#     scripts/format.sh FILE...    format only the given files

set -u

root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd -P) || exit 1
ignore_file=$root/.clang-format-ignore
check=0
changed=0

die() {
	printf 'format.sh: %s\n' "$*" >&2
	exit 1
}

absolute() {
	dir=$(CDPATH='' cd -- "$(dirname -- "$1")" && pwd -P) || return 1
	printf '%s/%s\n' "${dir%/}" "$(basename -- "$1")"
}

is_ignored() {
	[ -f "$ignore_file" ] || return 1
	while read -r pattern || [ -n "$pattern" ]; do
		case $pattern in
		'' | '#'*) continue ;;
		esac
		# shellcheck disable=SC2254
		case $1 in
		$pattern) return 0 ;;
		esac
	done <"$ignore_file"
	return 1
}

# Filters clang-format output. $1 says whether the last line ends with a newline.
space_functions() {
	LC_ALL=C awk -v final_newline="$1" '
	function ltrim(s) {
		sub(leading, "", s)
		return s
	}

	function starts_with(s, prefix) {
		return substr(s, 1, length(prefix)) == prefix
	}

	# Trailing whitespace in s is ignored.
	function ends_with(s, suffix) {
		sub(trailing, "", s)
		return length(s) >= length(suffix) && substr(s, length(s) - length(suffix) + 1) == suffix
	}

	# A function directly after one of these keeps whatever spacing it has.
	function is_conditional(s) {
		s = ltrim(s)
		return starts_with(s, "#if") || starts_with(s, "#else") || starts_with(s, "#elif")
	}

	# Number of the first line of the comment block sitting directly above line start.
	function comment_start(start,    k, opening) {
		k = start - 1
		while (k >= 1) {
			if (starts_with(ltrim(line[k]), "//")) {
				k--
				continue
			}
			if (!ends_with(line[k], "*/"))
				break
			opening = k
			while (opening >= 1 && index(line[opening], "/*") == 0)
				opening--
			if (opening < 1 || !starts_with(ltrim(line[opening]), "/*"))
				break
			k = opening - 1
		}
		return k + 1
	}

	BEGIN {
		blank_lines = 2
		leading = "^[ \t\r\f\v]+"
		trailing = "[ \t\r\f\v]+$"
		# The line above a function name when the return type is on its own line.
		return_type = "^[A-Za-z_][A-Za-z0-9_ \t*]*$"
	}

	{
		line[NR] = $0
	}

	END {
		# Relies on the clang-format style: the opening brace of a function body is
		# alone at column 0, right after a declarator that ends with ")".
		for (i = 2; i <= NR; i++) {
			if (line[i] != "{" || !ends_with(line[i - 1], ")"))
				continue
			first = i - 1
			while (first > 1 && (substr(line[first], 1, 1) == " " || substr(line[first], 1, 1) == "\t"))
				first--
			if (first > 1 && line[first - 1] ~ return_type)
				first--
			start[comment_start(first)] = 1
		}

		n = 0
		for (i = 1; i <= NR; i++) {
			if (i in start) {
				blanks = 0
				while (n > 0 && ltrim(out[n]) == "") {
					n--
					blanks++
				}
				if (n > 0 && !is_conditional(out[n]))
					blanks = blank_lines
				for (; blanks > 0; blanks--)
					out[++n] = ""
			}
			out[++n] = line[i]
		}

		for (i = 1; i < n; i++)
			print out[i]
		if (n > 0 && final_newline)
			print out[n]
		else if (n > 0)
			printf "%s", out[n]
	}
	'
}

format_file() {
	path=$(absolute "$1") || die "no such file: $1"
	raw=$tmp/raw
	result=$tmp/result

	clang-format "$path" >"$raw" || die "clang-format failed on $path"
	if grep -q '[^[:space:]]' "$path" && ! grep -q '[^[:space:]]' "$raw"; then
		die "clang-format failed on $path"
	fi

	final_newline=1
	[ -n "$(tail -c 1 "$raw")" ] && final_newline=0
	tr -d '\r' <"$raw" | space_functions "$final_newline" >"$result" ||
		die "cannot process $path"
	tr -d '\r' <"$path" | cmp -s - "$result" && return

	changed=1
	case $path in
	"$root"/*) path_shown=${path#"$root"/} ;;
	*) path_shown=$path ;;
	esac
	if [ "$check" -eq 1 ]; then
		printf 'would reformat %s\n' "$path_shown"
	else
		cat "$result" >"$path" || die "cannot write $path"
		printf 'reformatted %s\n' "$path_shown"
	fi
}

command -v clang-format >/dev/null 2>&1 || die "clang-format is not installed"

for arg; do
	shift
	if [ "$arg" = --check ]; then
		check=1
	else
		set -- "$@" "$arg"
	fi
done

tmp=$(mktemp -d) || die "cannot create a temporary directory"
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

if [ $# -gt 0 ]; then
	for file; do
		[ -f "$file" ] || die "no such file: $file"
	done
	for file; do
		format_file "$file"
	done
else
	git -C "$root" ls-files --cached --others --exclude-standard -- '*.c' '*.h' \
		>"$tmp/files" 2>/dev/null ||
		die "not a git repository; pass the files to format explicitly"
	while IFS= read -r name; do
		is_ignored "$name" && continue
		[ -f "$root/$name" ] || continue
		format_file "$root/$name"
	done <"$tmp/files"
fi

[ "$check" -eq 1 ] && [ "$changed" -eq 1 ] && exit 1
exit 0
