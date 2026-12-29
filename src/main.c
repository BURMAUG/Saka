#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "setup/setup.h"
#include "log/log.h"


static void
print_usage(void)
{
	printf("Usage: ting [COMMAND|OPTION]\n\n"
	       "Commands:\n"
	       "  cd [PATH]    Track dwell time in PATH (default: $PWD)\n"
	       "  ls, list     List frequently dwelled directories\n"
	       "  ds           List frequently dwelled directories with dwell statistics\n"
	       "  env          Print shell export for the top dev project\n"
	       "  stop, flush  Stop tracking and finalize dwell duration\n\n"
	       "Options:\n"
	       "  -l, --list   List frequently dwelled directories\n"
	       "  -e, --env    Print shell export for the top dev project\n"
	       "  -s, --stats  List frequently dwelled directories with dwell statistics\n"
	       "  -h, --help   Show this help message\n");
}


int
main(int argc, char **argv)
{
	optind = 1;

	const char *home = getenv("HOME");
	const char *pwd = getenv("PWD");
	const char *custom_store = getenv("TING_STORE_FILE");
	char *new_store = NULL;

	if (custom_store != NULL && custom_store[0] != '\0')
	{
		size_t clen = strlen(custom_store);
		new_store = malloc(clen + 1);
		if (new_store == NULL)
		{
			LOG_ERROR("unable to allocate the store path\n");
			return -1;
		}
		memcpy(new_store, custom_store, clen + 1);
	}
	else
	{
		if (home == NULL)
		{
			LOG_ERROR("unable to determine store path: HOME not set\n");
			return -1;
		}
		size_t len = strlen(home);
		size_t t_len = strlen(STORE_FILE);
		new_store = malloc(len + t_len + 1);
		if (new_store == NULL)
		{
			LOG_ERROR("unable to allocate the store path\n");
			return -1;
		}
		memcpy(new_store, home, len);
		memcpy(new_store + len, STORE_FILE, t_len);
		new_store[len + t_len] = '\0';
	}

	LOG_WARN("new_path: %s\n", new_store);
	LOG_INFO("cd_target_path: %s\n", pwd);

	if (argc > 1 && argv[1] != NULL && argv[1][0] != '-')
	{
		if (strcmp(argv[1], "env") == 0)
		{
			int rc = emit_env_exports(new_store);
			free(new_store);
			return rc;
		}
		if (strcmp(argv[1], "ls") == 0 || strcmp(argv[1], "list") == 0)
		{
			int rc;
			if (argc > 2 && argv[2] != NULL &&
			    (strcmp(argv[2], "-s") == 0 || strcmp(argv[2], "-ds") == 0 ||
			     strcmp(argv[2], "--stats") == 0))
			{
				rc = emit_list_stats(new_store);
			}
			else
			{
				rc = emit_list(new_store);
			}
			free(new_store);
			return rc;
		}
		if (strcmp(argv[1], "ds") == 0)
		{
			int rc = emit_list_stats(new_store);
			free(new_store);
			return rc;
		}
		if (strcmp(argv[1], "stop") == 0 || strcmp(argv[1], "flush") == 0)
		{
			int fd = setup_target_path(NULL, new_store, 0);
			free(new_store);
			return (fd < 0) ? -1 : 0;
		}
		if (strcmp(argv[1], "cd") == 0)
		{
			const char *target = (argc > 2 && argv[2] != NULL && argv[2][0] != '\0')
			                         ? argv[2]
			                         : pwd;
			int fd = setup_target_path(target, new_store, 1);
			if (fd < 0)
			{
				LOG_ERROR("unsuccessfully opened and started log files argc %i\n", argc);
				free(new_store);
				return fd;
			}
			free(new_store);
			LOG_INFO("successfully opened and started log files\n");
			return 0;
		}

		const char *target = argv[1];
		int fd = setup_target_path(target, new_store, 1);
		if (fd < 0)
		{
			LOG_ERROR("unsuccessfully opened and started log files argc %i\n", argc);
			free(new_store);
			return fd;
		}
		free(new_store);
		LOG_INFO("successfully opened and started log files\n");
		return 0;
	}

	struct option longopts[] = {
		{"env", no_argument, NULL, 'e'},
		{"list", no_argument, NULL, 'l'},
		{"stats", no_argument, NULL, 's'},
		{"sort", optional_argument, NULL, 's'},
		{"help", no_argument, NULL, 'h'},
		{0, 0, 0, 0}
	};

	int c;
	while ((c = getopt_long(argc, argv, "eldsh", longopts, NULL)) != -1)
	{
		switch (c)
		{
			case 'e':
			{
				int rc = emit_env_exports(new_store);
				free(new_store);
				return rc;
			}
			case 'l':
			{
				int rc = emit_list(new_store);
				free(new_store);
				return rc;
			}
			case 'd':
			case 's':
			{
				int rc = emit_list_stats(new_store);
				free(new_store);
				return rc;
			}
			case 'h':
				print_usage();
				free(new_store);
				return 0;
			default:
				print_usage();
				free(new_store);
				return -1;
		}
	}

	int fd = setup_target_path(pwd, new_store, 1);
	if (fd < 0)
	{
		LOG_ERROR("unsuccessfully opened and started log files argc %i\n", argc);
		free(new_store);
		return fd;
	}
	free(new_store);
	LOG_INFO("successfully opened and started log files\n");
	return 0;
}
