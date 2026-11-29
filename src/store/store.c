#include "store.h"
#include "log/log.h"

#include <errno.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>


int
read_fd_to_string(int fd, char *buf, size_t cap)
{
	if (fd < 0 || buf == NULL || cap == 0)
		return -1;

	ssize_t n = read(fd, buf, cap - 1);
	if (n < 0)
	{
		buf[0] = '\0';
		return -1;
	}

	buf[n] = '\0';
	LOG_DEBUG("lookup_vals: %s\nwhat is r_fd: %zd\nwhat is fd: %d", buf, n, fd);
	return (int)n;
}


char *
read_fd_all(int fd)
{
	if (fd < 0)
		return NULL;

	size_t cap = 4096;
	struct stat st;
	if (fstat(fd, &st) == 0 && st.st_size > 0)
		cap = (size_t)st.st_size + 1;

	char *buf = malloc(cap);
	if (buf == NULL)
		return NULL;

	size_t len = 0;
	for (;;)
	{
		if (len + 1 == cap)
		{
			char *grown = realloc(buf, cap * 2);
			if (grown == NULL)
			{
				free(buf);
				return NULL;
			}
			buf = grown;
			cap *= 2;
		}

		ssize_t n = read(fd, buf + len, cap - 1 - len);
		if (n < 0)
		{
			if (errno == EINTR)
				continue;
			free(buf);
			return NULL;
		}
		if (n == 0)
			break;
		len += (size_t)n;
	}

	buf[len] = '\0';
	return buf;
}


// this is where I'd have to update or marking it active
// start the time
// end the time
// increament frequency
int
write_string_fd(int fd, const char *buf)
{
	if (fd < 0 || buf == NULL)
		return -1;

	size_t len = strlen(buf);
	size_t off = 0;
	while (off < len)
	{
		ssize_t w = write(fd, buf + off, len - off);
		if (w <= 0)
			return -1;
		off += (size_t)w;
	}
	return 0;
}
