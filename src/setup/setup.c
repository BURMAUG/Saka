#include "setup/setup.h"
#include "stats/stats.h"
#include "stdlib.h"
#include "store/store.h"
#include "string.h"
#include "log/log.h"
#include <stddef.h>
#include <stdio.h>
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
//#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

const char *former_path;

entry entries[MAX_ENTRIES];
size_t entry_count = 0;

/* entries[].path points into store_buffer, so it lives until the next load. */
static char *store_buffer = NULL;
static int entries_truncated = 0;

int look_up_storage_for_active_path(int fd, const char *target_path);
void load_entries();


void
print_entry(const entry *e)
{
	LOG_INFO("path=%s freq=%lu duration=%llu active=%u start=%lld\n", e->path, e->frequency,
	         e->duration, e->is_active, (long long)e->start_t);
}


int
save_entries(int fd)
{
	if (entries_truncated)
	{
		LOG_ERROR("store has more than %d entries, not rewriting it\n", MAX_ENTRIES);
		return -1;
	}

	char *buf = NULL;
	size_t len = 0;
	FILE *out = open_memstream(&buf, &len);
	if (out == NULL)
	{
		LOG_ERROR("unable to build store contents\n");
		return -1;
	}

	for (size_t i = 0; i < entry_count; i++)
	{
		const entry *e = &entries[i];
		fprintf(out, "%s,%lu,%llu,%u,%lld\n", e->path, e->frequency, e->duration,
		        e->is_active, (long long)e->start_t);
	}
	if (fclose(out) != 0)
	{
		free(buf);
		LOG_ERROR("unable to build store contents\n");
		return -1;
	}

	int r = 0;
	if (lseek(fd, 0, SEEK_SET) < 0 || ftruncate(fd, 0) < 0 || write_string_fd(fd, buf) != 0)
	{
		LOG_ERROR("unable to rewrite store with fd: %i\n", fd);
		r = -1;
	}
	free(buf);
	return r;
}


/* Write the store to a temporary file and rename it over store_path, so a
 * failed or interrupted write leaves the previous store intact. */
static int
persist_entries(const char *store_path)
{
	size_t len = strlen(store_path) + sizeof(".tmp");
	char *tmp_path = malloc(len);
	if (tmp_path == NULL)
		return -1;
	snprintf(tmp_path, len, "%s.tmp", store_path);

	int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
	{
		free(tmp_path);
		return -1;
	}

	int r = save_entries(fd);
	if (close(fd) != 0)
		r = -1;
	if (r == 0 && rename(tmp_path, store_path) != 0)
		r = -1;
	if (r != 0)
		unlink(tmp_path);

	free(tmp_path);
	return r;
}


int
setup_target_path(const char *target_path, char *rumbu, int is_active)
{

	former_path = getenv("OLDPWD");
	LOG_INFO("format: %s", former_path);
	if (former_path != NULL)
	{
		LOG_INFO("format: %S", former_path);
		fflush(stdout);
		if (target_path != NULL && strcmp(target_path, former_path) != 0)
		{
			former_path = target_path;
			LOG_INFO("format: %s", former_path);
			fflush(stdout);
		}
	}
	else
	{
		former_path = target_path;
		LOG_INFO("not__", former_path);
		fflush(stdout);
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
	int looked_up = look_up_storage_for_active_path(fd, target_path);
	close(fd);
	if (looked_up < 0 || persist_entries(rumbu) != 0)
		return -1;

	LOG_DEBUG("path: %s\n", target_path);

	return 0;
}


int
look_up_storage_for_active_path(int fd, const char *target_path)
{
	free(store_buffer);
	store_buffer = read_fd_all(fd);
	if (store_buffer == NULL)
	{
		LOG_ERROR("unable to read store with fd: %i\n", fd);
		return -1;
	}
	LOG_DEBUG("in_buffer_values: %s", store_buffer);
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
	}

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
	char *save = NULL;
	char *line = strtok_r(store_buffer, "\n", &save);
	entry_count = 0;
	entries_truncated = 0;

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

	entries_truncated = line != NULL;
}
