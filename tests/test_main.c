#ifdef main
#undef main
#endif

#include "test_harness.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

int ting_main(int argc, char **argv);

static char test_home[] = "/tmp/tingone-main-XXXXXX";


/* ting_main builds the store path from HOME, so every test runs against a
 * private HOME and never opens the user's real store. */
static int
enter_test_home(void)
{
	if (mkdtemp(test_home) == NULL)
		return -1;

	char cmd[1024];
	snprintf(cmd, sizeof(cmd), "mkdir -p '%s/.local/share/ting'", test_home);
	if (system(cmd) != 0)
		return -1;

	return setenv("HOME", test_home, 1);
}


static void
leave_test_home(void)
{
	char cmd[1024];
	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", test_home);
	system(cmd);
}


static void
test_main_no_args(void)
{
	char *argv[] = {"ting", NULL};
	int r = ting_main(1, argv);
	ASSERT_INT_EQ(r, 0);
}


static void
test_main_cd_missing_path(void)
{
	char *argv[] = {"ting", "cd", NULL};
	int r = ting_main(2, argv);
	ASSERT_INT_EQ(r, 0);
}


static void
test_main_cd_success(void)
{
	char tmpl[] = "/tmp/tingone-home-XXXXXX";
	char *home = mkdtemp(tmpl);
	ASSERT_TRUE(home != NULL);

	char store_dir[512];
	snprintf(store_dir, sizeof(store_dir), "%s/.local/share/ting", home);
	char cmd[1024];
	snprintf(cmd, sizeof(cmd), "mkdir -p '%s'", store_dir);
	ASSERT_INT_EQ(system(cmd), 0);

	char *old_home = getenv("HOME");
	setenv("HOME", home, 1);

	char *argv[] = {"ting", "cd", "/tmp", NULL};
	int r = ting_main(3, argv);
	ASSERT_INT_EQ(r, 0);

	if (old_home)
		setenv("HOME", old_home, 1);
	else
		unsetenv("HOME");

	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", home);
	system(cmd);
}


static void
test_main_cd_open_failure(void)
{
	char tmpl[] = "/tmp/tingone-home-XXXXXX";
	char *home = mkdtemp(tmpl);
	ASSERT_TRUE(home != NULL);
	/* make .local/share/ting/log a directory so open(O_RDWR) fails */
	char store_dir[512];
	snprintf(store_dir, sizeof(store_dir), "%s/.local/share/ting/log", home);
	char cmd[1024];
	snprintf(cmd, sizeof(cmd), "mkdir -p '%s'", store_dir);
	ASSERT_INT_EQ(system(cmd), 0);

	char *old_home = getenv("HOME");
	setenv("HOME", home, 1);

	char *argv[] = {"ting", "cd", "/tmp", NULL};
	int r = ting_main(3, argv);
	ASSERT_INT_EQ(r, -1);

	if (old_home)
		setenv("HOME", old_home, 1);
	else
		unsetenv("HOME");

	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", home);
	system(cmd);
}


static void
test_main_env_verb(void)
{
	/* store under the private HOME set up by enter_test_home() */
	char store[1024];
	snprintf(store, sizeof(store), "%s/.local/share/ting/log", test_home);
	FILE *f = fopen(store, "w");
	ASSERT_TRUE(f != NULL);
	if (f)
	{
		fputs("/etc/.develop/projects/c/jaide/de,4,120,0,0\n", f);
		fclose(f);
	}

	char *argv[] = {"ting", "env", NULL};
	int r = ting_main(2, argv);
	ASSERT_INT_EQ(r, 0);
	unlink(store);
}


static void
test_main_env_verb_missing_store(void)
{
	char store[1024];
	snprintf(store, sizeof(store), "%s/.local/share/ting/log", test_home);
	unlink(store);

	char *argv[] = {"ting", "env", NULL};
	int r = ting_main(2, argv);
	ASSERT_INT_EQ(r, -1);
}


static void
test_main_other_command(void)
{
	char *argv[] = {"ting", "ls", "/tmp", NULL};
	int r = ting_main(3, argv);
	ASSERT_INT_EQ(r, 0);
}


static void
test_main_list_verb(void)
{
	char store[1024];
	snprintf(store, sizeof(store), "%s/.local/share/ting/log", test_home);
	FILE *f = fopen(store, "w");
	ASSERT_TRUE(f != NULL);
	if (f)
	{
		fputs("/dir/a,5,100,0,0\n/dir/b,2,500,0,0\n", f);
		fclose(f);
	}

	char *argv[] = {"ting", "list", NULL};
	int r = ting_main(2, argv);
	ASSERT_INT_EQ(r, 0);
	unlink(store);
}


static void
test_main_flag_list(void)
{
	char store[1024];
	snprintf(store, sizeof(store), "%s/.local/share/ting/log", test_home);
	FILE *f = fopen(store, "w");
	ASSERT_TRUE(f != NULL);
	if (f)
	{
		fputs("/dir/a,5,100,0,0\n", f);
		fclose(f);
	}

	char *argv[] = {"ting", "-l", NULL};
	int r = ting_main(2, argv);
	ASSERT_INT_EQ(r, 0);
	unlink(store);
}


static void
test_main_flag_env(void)
{
	char store[1024];
	snprintf(store, sizeof(store), "%s/.local/share/ting/log", test_home);
	FILE *f = fopen(store, "w");
	ASSERT_TRUE(f != NULL);
	if (f)
	{
		fputs("/etc/.develop/projects/c/jaide/de,4,120,0,0\n", f);
		fclose(f);
	}

	char *argv[] = {"ting", "-e", NULL};
	int r = ting_main(2, argv);
	ASSERT_INT_EQ(r, 0);
	unlink(store);
}


static void
test_main_ds_verb(void)
{
	char store[1024];
	snprintf(store, sizeof(store), "%s/.local/share/ting/log", test_home);
	FILE *f = fopen(store, "w");
	ASSERT_TRUE(f != NULL);
	if (f)
	{
		fputs("/dir/a,5,100,0,0\n", f);
		fclose(f);
	}

	char *argv[] = {"ting", "ds", NULL};
	int r = ting_main(2, argv);
	ASSERT_INT_EQ(r, 0);
	unlink(store);
}


static void
test_main_stop_verb(void)
{
	char *argv[] = {"ting", "stop", NULL};
	int r = ting_main(2, argv);
	ASSERT_INT_EQ(r, 0);
}


static void
test_main_help_flag(void)
{
	char *argv[] = {"ting", "--help", NULL};
	int r = ting_main(2, argv);
	ASSERT_INT_EQ(r, 0);
}


int
main(void)
{
	if (enter_test_home() != 0)
	{
		fprintf(stderr, "FAIL: could not create a private HOME for the tests\n");
		return 1;
	}

	RUN_TEST(test_main_no_args);
	RUN_TEST(test_main_cd_missing_path);
	RUN_TEST(test_main_cd_success);
	RUN_TEST(test_main_cd_open_failure);
	RUN_TEST(test_main_env_verb);
	RUN_TEST(test_main_env_verb_missing_store);
	RUN_TEST(test_main_other_command);
	RUN_TEST(test_main_list_verb);
	RUN_TEST(test_main_flag_list);
	RUN_TEST(test_main_flag_env);
	RUN_TEST(test_main_ds_verb);
	RUN_TEST(test_main_stop_verb);
	RUN_TEST(test_main_help_flag);

	leave_test_home();
	TEST_SUMMARY();
}
