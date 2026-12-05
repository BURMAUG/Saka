//#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include "setup/setup.h"
#include "log/log.h"


int
main(int argc, char **argv)
{
	// call stats to take the path
	// argv[2]
	// i need to know when to stop the watch
	// if another cd is made I need to stop any current timer
	// because it means I am out of the current target_path
	const char *home = getenv("HOME");
	const char *pwd = getenv("PWD");
	int t_len = strlen(STORE_FILE);
	int len = strlen(home);

	char *new_store = malloc(len + t_len + 1);
	if (new_store == NULL)
	{
		LOG_ERROR("unable to allocate the store path\n");
		return -1;
	}
	// I need concate home and path
	// stitch path
	memcpy(new_store, home, len);
	memcpy(new_store + len, STORE_FILE, t_len);
	new_store[len + t_len] = '\0';

	LOG_INFO("new_path: %s\n", new_store);
	LOG_INFO("cd_target_path: %s\n", pwd);

	// `ting env` prints an export line for the top dev project;
	// meant to be sourced by the shell: eval "$(ting env)"
	if (argc > 1 && strcmp(argv[1], "env") == 0)
	{
		int rc = emit_env_exports(new_store);
		free(new_store);
		return rc;
	}

	// argv[2] is the need path you cd into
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
