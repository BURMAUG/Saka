/* Branch-coverage tests for the DEV_<PROJECT> env feature.
 *
 * Includes setup.c directly (instead of linking setup_lib) so the static
 * helpers project_after_develop(), project_env_name(), top_dev_project()
 * and compare_duration_desc() can be exercised on every branch, including
 * the buffer-truncation guards that are unreachable through the public API.
 */
#include "setup/setup.c"

#include "test_harness.h"

#include <fcntl.h>
#include <unistd.h>


static void
reset_state(void)
{
	entry_count = 0;
	memset(entries, 0, sizeof(entries));
	memset(log_buffer, 0, sizeof(log_buffer));
	unsetenv("DEV_JAIDE");
	unsetenv("DEV_JAIDE_LINK");
	unsetenv("DEV_MY_APP9");
}


/* ---- stdout capture (emit_env_exports prints to stdout) ---- */

static int th_saved_stdout = -1;


static void
capture_begin(const char *path)
{
	fflush(stdout);
	th_saved_stdout = dup(STDOUT_FILENO);
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	dup2(fd, STDOUT_FILENO);
	close(fd);
}


static void
capture_end(void)
{
	fflush(stdout);
	dup2(th_saved_stdout, STDOUT_FILENO);
	close(th_saved_stdout);
	th_saved_stdout = -1;
}


static char *
read_whole_file(const char *path)
{
	FILE *f = fopen(path, "r");
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *buf = malloc((size_t)n + 1);
	if (!buf)
	{
		fclose(f);
		return NULL;
	}
	size_t r = fread(buf, 1, (size_t)n, f);
	buf[r] = '\0';
	fclose(f);
	return buf;
}


/* ---- compare_duration_desc: <, >, == branches ---- */


static void
test_compare_duration_desc(void)
{
	entry a = {0}, b = {0};

	a.duration = 1;
	b.duration = 2;
	ASSERT_TRUE(compare_duration_desc(&a, &b) > 0); /* a < b -> after */
	ASSERT_TRUE(compare_duration_desc(&b, &a) < 0); /* a > b -> before */
	b.duration = 1;
	ASSERT_INT_EQ(compare_duration_desc(&a, &b), 0); /* equal */
}


/* ---- project_after_develop: every branch ---- */


static void
test_extract_dot_develop(void)
{
	char out[256];
	ASSERT_TRUE(project_after_develop("/etc/.develop/projects/c/jaide/de", out, sizeof(out)) !=
	            NULL);
	ASSERT_STR_EQ(out, "jaide");
}


static void
test_extract_developer(void)
{
	char out[256];
	ASSERT_TRUE(project_after_develop("/a/etc/developer/project/go/jaide_link/s", out,
	                                  sizeof(out)) != NULL);
	ASSERT_STR_EQ(out, "jaide_link");
}


static void
test_extract_no_marker(void)
{
	char out[256];
	ASSERT_TRUE(project_after_develop("/var/misc", out, sizeof(out)) == NULL);
}


static void
test_extract_marker_without_slash(void)
{
	/* ".develop" present but never followed by '/', and no "developer/" */
	char out[256];
	ASSERT_TRUE(project_after_develop("/etc/.develop", out, sizeof(out)) == NULL);
}


static void
test_extract_too_shallow(void)
{
	/* marker present but fewer than two components to skip */
	char out[256];
	ASSERT_TRUE(project_after_develop("/etc/.develop/projects", out, sizeof(out)) == NULL);
	ASSERT_TRUE(project_after_develop("/etc/.develop/projects/c", out, sizeof(out)) == NULL);
}


static void
test_extract_empty_component(void)
{
	/* layout deep enough but project name empty: strcspn == 0 */
	char out[256];
	ASSERT_TRUE(project_after_develop("/etc/.develop/projects/c/", out, sizeof(out)) == NULL);
	ASSERT_TRUE(project_after_develop("/etc/developer/project/go/", out, sizeof(out)) == NULL);
}


static void
test_extract_name_too_long(void)
{
	/* len >= out_size -> NULL ("jaide" needs 6 bytes) */
	char out[5];
	ASSERT_TRUE(project_after_develop("/etc/.develop/projects/c/jaide/de", out, sizeof(out)) ==
	            NULL);
}


static void
test_extract_last_component(void)
{
	/* project name at end of string (strcspn stops at '\0', not '/') */
	char out[256];
	ASSERT_TRUE(project_after_develop("/etc/developer/project/go/tail", out, sizeof(out)) !=
	            NULL);
	ASSERT_STR_EQ(out, "tail");
}


/* ---- project_env_name: alnum, non-alnum, truncation branches ---- */


static void
test_env_name_upper_and_separators(void)
{
	char var[64];
	project_env_name("my-app.9", var, sizeof(var));
	ASSERT_STR_EQ(var, "DEV_MY_APP_9");
}


static void
test_env_name_truncated(void)
{
	/* out_size 6: "DEV_" + 1 char fits, rest dropped */
	char var[6];
	project_env_name("jaide", var, sizeof(var));
	ASSERT_STR_EQ(var, "DEV_J");

	/* out_size 5: only "DEV_" fits, loop body never runs */
	char tiny[5];
	project_env_name("jaide", tiny, sizeof(tiny));
	ASSERT_STR_EQ(tiny, "DEV_");
}


/* ---- top_dev_project: found / not found / top-3 cap ---- */


static void
test_top_project_picks_highest_duration(void)
{
	reset_state();
	entries[0] = (entry){.path = "/etc/developer/project/go/jaide_link/s", .duration = 40};
	entries[1] = (entry){.path = "/etc/.develop/projects/c/jaide/de", .duration = 120};
	entries[2] = (entry){.path = "/var/misc", .duration = 999};
	entry_count = 3;

	char var[64];
	const entry *top = top_dev_project(var, sizeof(var));
	ASSERT_TRUE(top != NULL);
	ASSERT_STR_EQ(var, "DEV_JAIDE");
	ASSERT_STR_EQ(top->path, "/etc/.develop/projects/c/jaide/de");
}


static void
test_top_project_none_match(void)
{
	reset_state();
	entries[0] = (entry){.path = "/var/misc", .duration = 10};
	entry_count = 1;

	char var[64];
	ASSERT_TRUE(top_dev_project(var, sizeof(var)) == NULL);
}


static void
test_top_project_only_top_five_considered(void)
{
	reset_state();
	entries[0] = (entry){.path = "/a", .duration = 700};
	entries[1] = (entry){.path = "/b", .duration = 600};
	entries[2] = (entry){.path = "/c", .duration = 500};
	entries[3] = (entry){.path = "/d", .duration = 400};
	/* dev project ranked 5th: still within the top-5 window */
	entries[4] = (entry){.path = "/etc/.develop/projects/c/jaide/de",
	                     .duration = 300};
	entry_count = 5;

	char var[64];
	const entry *top = top_dev_project(var, sizeof(var));
	ASSERT_TRUE(top != NULL);
	ASSERT_STR_EQ(var, "DEV_JAIDE");

	/* push the dev project to rank 6: now outside the window */
	reset_state();
	entries[0] = (entry){.path = "/a", .duration = 700};
	entries[1] = (entry){.path = "/b", .duration = 600};
	entries[2] = (entry){.path = "/c", .duration = 500};
	entries[3] = (entry){.path = "/d", .duration = 400};
	entries[4] = (entry){.path = "/e", .duration = 300};
	entries[5] = (entry){.path = "/etc/.develop/projects/c/jaide/de",
	                     .duration = 200};
	entry_count = 6;

	ASSERT_TRUE(top_dev_project(var, sizeof(var)) == NULL);
}


static void
test_top_project_empty_store(void)
{
	reset_state();
	char var[64];
	ASSERT_TRUE(top_dev_project(var, sizeof(var)) == NULL);
}


/* ---- set_env: match / no match branches ---- */


static void
test_set_env_sets_variable(void)
{
	reset_state();
	entries[0] = (entry){.path = "/etc/.develop/projects/c/jaide/de", .duration = 5};
	entry_count = 1;

	set_env(entries);
	const char *v = getenv("DEV_JAIDE");
	ASSERT_TRUE(v != NULL);
	ASSERT_STR_EQ(v, "/etc/.develop/projects/c/jaide/de");
}


static void
test_set_env_no_match_leaves_env_untouched(void)
{
	reset_state();
	entries[0] = (entry){.path = "/var/misc", .duration = 5};
	entry_count = 1;

	set_env(entries);
	ASSERT_TRUE(getenv("DEV_JAIDE") == NULL);
}


/* ---- emit_env_exports: open failure / match / no match branches ---- */


static void
test_emit_open_failure(void)
{
	reset_state();
	ASSERT_INT_EQ(emit_env_exports("/nonexistent-dir/ting-log"), -1);
}


static void
test_emit_prints_export(void)
{
	reset_state();
	char store[] = "/tmp/tingone-env-XXXXXX";
	int fd = mkstemp(store);
	ASSERT_TRUE(fd >= 0);
	const char *data = "/etc/.develop/projects/c/jaide/de,4,120,0,0\n/var/misc,9,999,0,0\n";
	ASSERT_TRUE(write(fd, data, strlen(data)) == (ssize_t)strlen(data));
	close(fd);

	char out[] = "/tmp/tingone-env-out-XXXXXX";
	int ofd = mkstemp(out);
	ASSERT_TRUE(ofd >= 0);
	close(ofd);

	capture_begin(out);
	int rc = emit_env_exports(store);
	capture_end();

	ASSERT_INT_EQ(rc, 0);
	char *printed = read_whole_file(out);
	ASSERT_TRUE(printed != NULL);
	ASSERT_TRUE(strstr(printed, "export DEV_JAIDE='/etc/.develop/projects/c/"
	                            "jaide/de'") != NULL);
	free(printed);
	unlink(store);
	unlink(out);
}


static void
test_emit_no_match_prints_nothing(void)
{
	reset_state();
	char store[] = "/tmp/tingone-env-XXXXXX";
	int fd = mkstemp(store);
	ASSERT_TRUE(fd >= 0);
	const char *data = "/var/misc,9,999,0,0\n";
	ASSERT_TRUE(write(fd, data, strlen(data)) == (ssize_t)strlen(data));
	close(fd);

	char out[] = "/tmp/tingone-env-out-XXXXXX";
	int ofd = mkstemp(out);
	ASSERT_TRUE(ofd >= 0);
	close(ofd);

	capture_begin(out);
	int rc = emit_env_exports(store);
	capture_end();

	ASSERT_INT_EQ(rc, 0);
	char *printed = read_whole_file(out);
	ASSERT_TRUE(printed != NULL);
	ASSERT_TRUE(strstr(printed, "export") == NULL);
	free(printed);
	unlink(store);
	unlink(out);
}


int
main(void)
{
	RUN_TEST(test_compare_duration_desc);
	RUN_TEST(test_extract_dot_develop);
	RUN_TEST(test_extract_developer);
	RUN_TEST(test_extract_no_marker);
	RUN_TEST(test_extract_marker_without_slash);
	RUN_TEST(test_extract_too_shallow);
	RUN_TEST(test_extract_empty_component);
	RUN_TEST(test_extract_name_too_long);
	RUN_TEST(test_extract_last_component);
	RUN_TEST(test_env_name_upper_and_separators);
	RUN_TEST(test_env_name_truncated);
	RUN_TEST(test_top_project_picks_highest_duration);
	RUN_TEST(test_top_project_none_match);
	RUN_TEST(test_top_project_only_top_five_considered);
	RUN_TEST(test_top_project_empty_store);
	RUN_TEST(test_set_env_sets_variable);
	RUN_TEST(test_set_env_no_match_leaves_env_untouched);
	RUN_TEST(test_emit_open_failure);
	RUN_TEST(test_emit_no_match_prints_nothing);
	RUN_TEST(test_emit_prints_export);
	TEST_SUMMARY();
}
