#include "setup/setup.h"
#include "stats/stats.h"
#include "stdlib.h"
#include "store/store.h"
#include "string.h"
#include "log/log.h"
#include <stddef.h>
#include <stdio.h>
#include <ctype.h>
#if __has_include("color.h")
//#include "color.h"
#else
static inline const char *
color_reset(void)
{
	return "";
}


static inline const char *
color_green(void)
{
	return "";
}


static inline const char *
color_red(void)
{
	return "";
}


static inline const char *
color_cyan(void)
{
	return "";
}


static inline const char *
color_yellow(void)
{
	return "";
}
#endif

#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <stdlib.h>

char log_buffer[BUFF_SIZE];
const char *former_path;

entry entries[MAX_ENTRIES];
size_t entry_count = 0;

int look_up_storage_for_active_path(int fd, const char *target_path);
void load_entries();
void set_env(entry *e);
void sort_by(entry *e, unsigned long long duration);


void
print_entry(const entry *e)
{
	LOG_INFO("path=%s freq=%lu duration=%llu active=%u start=%lld\n", e->path, e->frequency,
	         e->duration, e->is_active, (long long)e->start_t);
}


void
save_entries(int fd)
{
	if (lseek(fd, 0, SEEK_SET) < 0 || ftruncate(fd, 0) < 0)
	{
		LOG_ERROR("unable to rewrite store with fd: %i\n", fd);
		return;
	}

	for (size_t i = 0; i < entry_count; i++)
	{
		const entry *e = &entries[i];
		dprintf(fd, "%s,%lu,%llu,%u,%lld\n", e->path, e->frequency, e->duration,
		        e->is_active, (long long)e->start_t);
	}
}


int
setup_target_path(const char *target_path, char *rumbu, int is_active)
{

	former_path = getenv("OLDPWD");
	LOG_INFO("format: %s", former_path);
	if (former_path != NULL)
	{
		LOG_INFO("format: %S", former_path);
		if (target_path != NULL && strcmp(target_path, former_path) != 0)
		{
			former_path = target_path;
			LOG_INFO("format: %s", former_path);
		}
	}
	else
	{
		former_path = target_path;
		LOG_INFO("not__", former_path);
	}

	int fd = open(rumbu, O_RDWR | O_CREAT, 0644); // read and write now
	LOG_INFO("STORE_FILE:[%s] created/open with fd: %i\n", rumbu, fd);
	if (fd < 0)
	{
		LOG_ERROR("unable to created/open with fd: %i\n", fd);
		return -1;
	}
	//
	//int read =
	look_up_storage_for_active_path(fd, target_path);
	save_entries(fd);
	close(fd);

	LOG_DEBUG("path: %s\n", target_path);

	return 0;
}


int
look_up_storage_for_active_path(int fd, const char *target_path)
{
	read_fd_to_string(fd, log_buffer, BUFF_SIZE);
	// even after read_fd_to_string is complete and popped off the program stack
	// buffer is still populated with the values read;
	LOG_DEBUG("in_buffer_values: %s", log_buffer);
	load_entries();

	time_t now = time(NULL);
	entry *target = NULL;

	for (size_t i = 0; i < entry_count; i++)
	{
		entry *e = &entries[i];

		if (e->is_active)
		{
			if (e->start_t > 0 && now > e->start_t)
			{
				e->duration += (unsigned long long)(now - e->start_t);
			}
			e->is_active = 0;
			e->start_t = 0;
		}

		if (target_path != NULL && strcmp(target_path, e->path) == 0)
		{
			LOG_INFO("found_pile");
			target = e;
		}
		else
		{
			print_entry(e);
		}
		// this should be where I set the environment variable
	}

	set_env(entries);
	if (target_path == NULL)
		return fd;

	if (target == NULL && entry_count < MAX_ENTRIES)
	{
		target = &entries[entry_count++];
		target->path = target_path;
		target->frequency = 0;
		target->duration = 0;
	}

	if (target != NULL)
	{
		++target->frequency;
		target->is_active = 1;
		target->start_t = now;
		print_entry(target);
	}
	else
	{
		LOG_ERROR("store is full, not tracking: %s\n", target_path);
	}

	// find target_path in the current buffer and split into tokens
	// update the target to active
	// start the intial time
	return fd;
}


void
load_entries()
{
	entry_count = 0;
	char *save = NULL;
	char *line = strtok_r(log_buffer, "\n", &save);

	while (line != NULL && entry_count < MAX_ENTRIES)
	{
		char *field = NULL;
		char *path = strtok_r(line, ",", &field);
		char *freq = strtok_r(NULL, ",", &field);
		char *duration = strtok_r(NULL, ",", &field);
		char *is_active = strtok_r(NULL, ",", &field);
		char *start_t = strtok_r(NULL, ",", &field);

		if (freq != NULL && duration != NULL && is_active != NULL)
		{
			entry *e = &entries[entry_count++];
			e->path = path;
			e->frequency = strtoul(freq, NULL, 10);
			e->duration = strtoull(duration, NULL, 10);
			e->is_active = (unsigned int)strtoul(is_active, NULL, 10);
			e->start_t = start_t ? (time_t)strtoll(start_t, NULL, 10) : 0;
		}

		line = strtok_r(NULL, "\n", &save);
	}
}


static int
compare_duration_desc(const void *a, const void *b)
{
	const entry *ea = a;
	const entry *eb = b;

	/* don't subtract: duration is unsigned long long, the difference
	   can't be safely narrowed to int */
	if (ea->duration < eb->duration)
		return 1; /* longest first */
	if (ea->duration > eb->duration)
		return -1;
	return 0;
}


/* Dev trees are laid out as <marker>/project/<program_name>/<project_name>/...
 * where the marker is ".develop" or "developer" and program_name is the
 * language, so the project name is the THIRD component after the marker:
 * "/etc/.develop/projects/c/jaide/de"     -> "jaide"
 * "/a/developer/project/go/jaide_link/s"  -> "jaide_link"
 * Returns NULL when the marker is missing or the layout is too shallow. */
static const char *
project_after_develop(const char *path, char *out, size_t out_size)
{
	const char *p = strstr(path, ".develop/");
	if (p != NULL)
	{
		p += strlen(".develop/");
	}
	else
	{
		p = strstr(path, "developer/");
		if (p == NULL)
			return NULL;
		p += strlen("developer/");
	}

	/* skip the project dir and the program_name (language) components */
	for (int skip = 0; skip < 2; skip++)
	{
		p = strchr(p, '/');
		if (p == NULL)
			return NULL;
		p++;
	}

	size_t len = strcspn(p, "/");
	if (len == 0 || len >= out_size)
		return NULL;

	memcpy(out, p, len);
	out[len] = '\0';
	return out;
}


/* Build an env var name like "DEV_JAIDE" from a project name like
 * "jaide": uppercase it and turn anything that isn't a letter or digit
 * (e.g. '-', '.') into '_', since those aren't portable in var names. */
static void
project_env_name(const char *name, char *out, size_t out_size)
{
	size_t n = snprintf(out, out_size, "DEV_");

	for (size_t i = 0; name[i] != '\0' && n + 1 < out_size; i++, n++)
	{
		unsigned char c = (unsigned char)name[i];
		out[n] = isalnum(c) ? (char)toupper(c) : '_';
	}
	out[n] = '\0';
}


/* Find the top dev project by duration; on success fills var ("DEV_JAIDE")
 * and returns the matching entry, otherwise NULL. */
static const entry *
top_dev_project(char *var, size_t var_size)
{
	char name[256];

	qsort(entries, entry_count, sizeof(entry), compare_duration_desc);
	for (size_t i = 0; i < entry_count && i < 5; i++)
	{
		if (project_after_develop(entries[i].path, name, sizeof(name)) != NULL)
		{
			project_env_name(name, var, var_size);
			return &entries[i];
		}
	}
	return NULL;
}


//Note: for now we are going to use only the duration to sort
void
set_env(entry *e)
{
	char var[sizeof("DEV_") + 256];
	const entry *top = top_dev_project(var, sizeof(var));

	if (top != NULL)
		setenv(var, top->path, 1);
}


/* `ting env`: print an export line for the top dev project so a shell
 * can source it, e.g.  eval "$(ting env)"  ->  export DEV_JAIDE='/path' */
int
emit_env_exports(char *rumbu)
{
	int fd = open(rumbu, O_RDONLY);
	if (fd < 0)
	{
		LOG_ERROR("unable to open store for env: %s\n", rumbu);
		return -1;
	}
	read_fd_to_string(fd, log_buffer, BUFF_SIZE);
	close(fd);
	load_entries();

	char var[sizeof("DEV_") + 256];
	const entry *top = top_dev_project(var, sizeof(var));

	if (top != NULL)
		printf("export %s='%s'\n", var, top->path);
	return 0;
}


int
emit_list(char *rumbu)
{
	int fd = open(rumbu, O_RDONLY);
	if (fd < 0)
	{
		if (errno == ENOENT)
			return 0;
		LOG_ERROR("unable to open store for list: %s\n", rumbu);
		return -1;
	}
	read_fd_to_string(fd, log_buffer, BUFF_SIZE);
	close(fd);
	load_entries();

	time_t now = time(NULL);
	for (size_t i = 0; i < entry_count; i++)
	{
		if (entries[i].is_active && entries[i].start_t > 0 && now > entries[i].start_t)
		{
			entries[i].duration += (unsigned long long)(now - entries[i].start_t);
		}
	}

	qsort(entries, entry_count, sizeof(entry), compare_duration_desc);
	for (size_t i = 0; i < entry_count && i < 10; ++i)
	{
		if (entries[i].path != NULL)
			printf("%s\n", entries[i].path);
	}
	return 0;
}


int
emit_list_stats(char *rumbu)
{
	int fd = open(rumbu, O_RDONLY);
	if (fd < 0)
	{
		if (errno == ENOENT)
			return 0;
		LOG_ERROR("unable to open store for list stats: %s\n", rumbu);
		return -1;
	}
	read_fd_to_string(fd, log_buffer, BUFF_SIZE);
	close(fd);
	load_entries();

	time_t now = time(NULL);
	for (size_t i = 0; i < entry_count; i++)
	{
		if (entries[i].is_active && entries[i].start_t > 0 && now > entries[i].start_t)
		{
			entries[i].duration += (unsigned long long)(now - entries[i].start_t);
		}
	}

	qsort(entries, entry_count, sizeof(entry), compare_duration_desc);
	for (size_t i = 0; i < entry_count && i < 10; ++i)
	{
		if (entries[i].path != NULL)
			printf("%s\t%llus\n", entries[i].path, entries[i].duration);
	}
	return 0;
}

