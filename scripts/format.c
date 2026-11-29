/*
 * Format the C sources.
 *
 * Runs clang-format, then puts exactly two blank lines before every function
 * definition, which clang-format cannot do on its own.
 *
 *     cc -o build/format scripts/format.c
 *
 *     build/format            format every C file in the repository
 *     build/format --check    change nothing; exit 1 if a file would change
 *     build/format FILE...    format only the given files
 */

#define _XOPEN_SOURCE 700

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define BLANK_LINES 2

/* Top of the git checkout, or the current directory outside of one. */
static char *root;


_Noreturn static void
die(const char *fmt, ...)
{
	va_list args;
	fputs("format: ", stderr);
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fputc('\n', stderr);
	exit(1);
}


static void *
xmalloc(size_t size)
{
	void *ptr = malloc(size ? size : 1);
	if (ptr == NULL)
		die("out of memory");
	return ptr;
}


static const char *
skip_space(const char *s)
{
	while (isspace((unsigned char)*s))
		s++;
	return s;
}


static size_t
trimmed_length(const char *s)
{
	size_t n = strlen(s);
	while (n > 0 && isspace((unsigned char)s[n - 1]))
		n--;
	return n;
}


static char *
strip(char *s)
{
	s[trimmed_length(s)] = '\0';
	return (char *)skip_space(s);
}


static bool
is_blank(const char *s)
{
	return *skip_space(s) == '\0';
}


static bool
starts_with(const char *s, const char *prefix)
{
	return strncmp(s, prefix, strlen(prefix)) == 0;
}


/* Trailing whitespace in s is ignored. */
static bool
ends_with(const char *s, const char *suffix)
{
	size_t n = trimmed_length(s);
	size_t m = strlen(suffix);
	return n >= m && memcmp(s + n - m, suffix, m) == 0;
}


/* Reads fd to the end. Line endings come back as "\n", whatever they were. */
static char *
slurp(int fd, const char *name)
{
	size_t len = 0;
	size_t cap = 8192;
	char *text = xmalloc(cap);
	for (;;)
	{
		if (cap - len < 4096)
		{
			cap *= 2;
			text = realloc(text, cap);
			if (text == NULL)
				die("out of memory");
		}
		ssize_t n = read(fd, text + len, cap - len - 1);
		if (n < 0 && errno == EINTR)
			continue;
		if (n < 0)
			die("cannot read %s: %s", name, strerror(errno));
		if (n == 0)
			break;
		len += (size_t)n;
	}
	if (memchr(text, '\0', len) != NULL)
		die("%s: unexpected NUL byte", name);
	text[len] = '\0';

	char *dst = text;
	for (const char *src = text; *src != '\0'; src++)
	{
		if (*src != '\r')
		{
			*dst++ = *src;
			continue;
		}
		*dst++ = '\n';
		if (src[1] == '\n')
			src++;
	}
	*dst = '\0';
	return text;
}


static char *
read_file(const char *path)
{
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		die("cannot read %s: %s", path, strerror(errno));
	char *text = slurp(fd, path);
	close(fd);
	return text;
}


static void
write_file(const char *path, const char *text)
{
	FILE *file = fopen(path, "wb");
	if (file == NULL || fputs(text, file) == EOF || fclose(file) == EOF)
		die("cannot write %s: %s", path, strerror(errno));
}


static bool
is_file(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}


static char *
join_path(const char *dir, const char *name)
{
	size_t size = strlen(dir) + strlen(name) + 2;
	char *path = xmalloc(size);
	snprintf(path, size, "%s/%s", dir, name);
	return path;
}


/* Runs argv in cwd, stores what it printed in *output and returns its exit status,
 * which is 127 when the command could not be started. */
static int
run(const char *const argv[], const char *cwd, bool quiet, char **output)
{
	int fds[2];
	if (pipe(fds) != 0)
		die("pipe: %s", strerror(errno));

	pid_t pid = fork();
	if (pid < 0)
		die("fork: %s", strerror(errno));
	if (pid == 0)
	{
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		if (quiet)
		{
			int null = open("/dev/null", O_WRONLY);
			if (null >= 0)
				dup2(null, STDERR_FILENO);
		}
		if (cwd == NULL || chdir(cwd) == 0)
			execvp(argv[0], (char *const *)argv);
		_exit(127);
	}

	close(fds[1]);
	*output = slurp(fds[0], argv[0]);
	close(fds[0]);

	int status;
	while (waitpid(pid, &status, 0) < 0)
	{
		if (errno != EINTR)
			die("waitpid: %s", strerror(errno));
	}
	return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}


/* Splits text in place and returns the number of lines; a trailing newline
 * leaves an empty last line. */
static size_t
split_lines(char *text, char ***lines)
{
	size_t count = 1;
	for (const char *p = text; *p != '\0'; p++)
		count += *p == '\n';

	char **out = xmalloc(count * sizeof(*out));
	size_t n = 0;
	out[n++] = text;
	for (char *p = text; *p != '\0'; p++)
	{
		if (*p == '\n')
		{
			*p = '\0';
			out[n++] = p + 1;
		}
	}
	*lines = out;
	return count;
}


static size_t
source_files(char ***files)
{
	const char *const argv[] = {"git", "ls-files", "--cached", "--others", "--exclude-standard",
	                            "--",  "*.c",      "*.h",      NULL};
	char *listing;
	if (run(argv, root, true, &listing) != 0)
		die("not a git repository; pass the files to format explicitly");

	char **ignored = NULL;
	size_t ignored_count = 0;
	char *ignore_file = join_path(root, ".clang-format-ignore");
	if (access(ignore_file, F_OK) == 0)
	{
		ignored_count = split_lines(read_file(ignore_file), &ignored);
		for (size_t i = 0; i < ignored_count; i++)
			ignored[i] = strip(ignored[i]);
	}
	free(ignore_file);

	char **names;
	size_t name_count = split_lines(listing, &names);
	char **out = xmalloc(name_count * sizeof(*out));
	size_t n = 0;
	for (size_t i = 0; i < name_count; i++)
	{
		bool skip = names[i][0] == '\0';
		for (size_t j = 0; j < ignored_count && !skip; j++)
		{
			const char *pattern = ignored[j];
			skip = pattern[0] != '\0' && pattern[0] != '#' &&
			       fnmatch(pattern, names[i], FNM_NOESCAPE) == 0;
		}
		if (skip)
			continue;
		char *path = join_path(root, names[i]);
		if (is_file(path))
			out[n++] = path;
		else
			free(path);
	}
	*files = out;
	return n;
}


/* The line above a function name when the return type is on its own line. */
static bool
is_return_type(const char *line)
{
	const unsigned char *s = (const unsigned char *)line;
	if (!isalpha(*s) && *s != '_')
		return false;
	for (s++; *s != '\0'; s++)
	{
		if (!isalnum(*s) && *s != '_' && *s != ' ' && *s != '\t' && *s != '*')
			return false;
	}
	return true;
}


/* A function directly after one of these keeps whatever spacing it has. */
static bool
is_conditional(const char *line)
{
	line = skip_space(line);
	return starts_with(line, "#if") || starts_with(line, "#else") || starts_with(line, "#elif");
}


/* Index of the first line of the comment block sitting directly above lines[start]. */
static size_t
comment_start(char **lines, size_t start)
{
	size_t k = start;
	while (k > 0)
	{
		if (starts_with(skip_space(lines[k - 1]), "//"))
		{
			k--;
			continue;
		}
		if (!ends_with(lines[k - 1], "*/"))
			break;
		size_t opening = k - 1;
		while (opening > 0 && strstr(lines[opening], "/*") == NULL)
			opening--;
		if (!starts_with(skip_space(lines[opening]), "/*"))
			break;
		k = opening;
	}
	return k;
}


/* Marks the first line of each function definition, comments above it included.
 *
 * Relies on the clang-format style: the opening brace of a function body is
 * alone at column 0, right after a declarator that ends with ')'. */
static bool *
function_starts(char **lines, size_t count)
{
	bool *starts = xmalloc(count * sizeof(*starts));
	memset(starts, 0, count * sizeof(*starts));
	for (size_t i = 1; i < count; i++)
	{
		if (strcmp(lines[i], "{") != 0 || !ends_with(lines[i - 1], ")"))
			continue;
		size_t first = i - 1;
		while (first > 0 && (lines[first][0] == ' ' || lines[first][0] == '\t'))
			first--;
		if (first > 0 && is_return_type(lines[first - 1]))
			first--;
		starts[comment_start(lines, first)] = true;
	}
	return starts;
}


/* Consumes text and returns a new string. */
static char *
space_functions(char *text)
{
	char **lines;
	size_t count = split_lines(text, &lines);
	bool *starts = function_starts(lines, count);

	/* Each function start adds at most BLANK_LINES lines. */
	const char **out = xmalloc(count * (BLANK_LINES + 1) * sizeof(*out));
	size_t n = 0;
	for (size_t i = 0; i < count; i++)
	{
		if (starts[i])
		{
			size_t blanks = 0;
			while (n > 0 && is_blank(out[n - 1]))
			{
				n--;
				blanks++;
			}
			if (n > 0 && !is_conditional(out[n - 1]))
				blanks = BLANK_LINES;
			while (blanks-- > 0)
				out[n++] = "";
		}
		out[n++] = lines[i];
	}

	size_t size = 0;
	for (size_t i = 0; i < n; i++)
		size += strlen(out[i]) + 1;
	char *result = xmalloc(size);
	char *p = result;
	for (size_t i = 0; i < n; i++)
	{
		size_t len = strlen(out[i]);
		memcpy(p, out[i], len);
		p += len;
		*p++ = i + 1 < n ? '\n' : '\0';
	}

	free(out);
	free(starts);
	free(lines);
	free(text);
	return result;
}


static char *
formatted(const char *path, const char *original)
{
	const char *const argv[] = {"clang-format", path, NULL};
	char *output;
	int status = run(argv, root, false, &output);
	if (status != 0 || (!is_blank(original) && is_blank(output)))
		die("clang-format failed on %s", path);
	return space_functions(output);
}


static char *
find_root(void)
{
	const char *const argv[] = {"git", "rev-parse", "--show-toplevel", NULL};
	char *toplevel;
	const char *dir = run(argv, NULL, true, &toplevel) == 0 ? strip(toplevel) : ".";
	char *resolved = realpath(dir, NULL);
	if (resolved == NULL)
		die("cannot resolve %s: %s", dir, strerror(errno));
	free(toplevel);
	return resolved;
}


static const char *
relative_to_root(const char *path)
{
	size_t n = strlen(root);
	if (strncmp(path, root, n) == 0 && path[n] == '/')
		return path + n + 1;
	return path;
}


int
main(int argc, char **argv)
{
	const char *const probe[] = {"clang-format", "--version", NULL};
	char *version;
	if (run(probe, NULL, true, &version) == 127)
		die("clang-format is not installed");
	free(version);

	root = find_root();

	bool check = false;
	char **files = xmalloc((size_t)argc * sizeof(*files));
	size_t count = 0;
	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "--check") == 0)
		{
			check = true;
			continue;
		}
		char *path = realpath(argv[i], NULL);
		if (path == NULL || !is_file(path))
			die("no such file: %s", argv[i]);
		files[count++] = path;
	}
	if (count == 0)
		count = source_files(&files);

	bool changed = false;
	for (size_t i = 0; i < count; i++)
	{
		char *original = read_file(files[i]);
		char *result = formatted(files[i], original);
		if (strcmp(result, original) != 0)
		{
			changed = true;
			if (!check)
				write_file(files[i], result);
			printf("%s %s\n", check ? "would reformat" : "reformatted",
			       relative_to_root(files[i]));
		}
		free(result);
		free(original);
	}
	return check && changed;
}
