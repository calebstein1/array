#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

enum program_state
{
	INVALID = -1,
	CREATE,
	PUSH,
	GET,
	SET,
	LEN,
	HELP
};

const char *
get_tmp_dir(void)
{
#ifdef __APPLE__
	return getenv("TMPDIR");
#elif __linux__
	return getenv("XDG_RUNTIME_DIR");
#else
#error Unsupported platform
#endif
}

char *concat_filename(const char *path, const char *name)
{
	char *ret_path = malloc(strlen(path) + strlen(name) + 2); /* Caller must free */

	if (ret_path == NULL)
	{
		(void)fputs("malloc failed on concat_filename\n", stderr);

		return NULL;
	}
	(void)sprintf(ret_path, "%s/%s", path, name);

	return ret_path;
}

char *
create_working_dir(const char *tmp_dir, const char *name)
{
	char *path = concat_filename(tmp_dir, name);
	int mkdir_ret;

	if (path == NULL)
	{
		(void)fprintf(stderr, "concat_filename failed on create_working_dir\n");

		return NULL;
	}

	mkdir_ret = mkdir(path, 0700);
	if (mkdir_ret != 0 && errno != EEXIST)
	{
		(void)fprintf(stderr, "mkdir failed on create_working_dir: %s\n", strerror(errno));
		free(path);

		return NULL;
	}

	return path;
}

char *
get_file(const char *path, const char *name)
{
	char *file_path = concat_filename(path, name);

	if (file_path == NULL)
	{
		(void)fprintf(stderr, "concat_filename failed on create_file\n");

		return NULL;
	}

	return file_path;
}

enum program_state
determine_program_state(int argc, char *argv[])
{
	if (argc < 2 || argc > 4)
		return INVALID;

	if (strcmp(argv[1], "create") == 0 && argc == 3) return CREATE;
	if (strcmp(argv[1], "push") == 0 && argc == 4) return PUSH;
	if (strcmp(argv[1], "get") == 0 && argc == 4) return GET;
	if (strcmp(argv[1], "set") == 0 && argc == 4) return SET;
	if (strcmp(argv[1], "len") == 0 && argc == 3) return LEN;
	if (strcmp(argv[1], "help") == 0 && argc == 2) return HELP;

	return INVALID;
}

int
create_array(const char *path, char *argv[])
{
	char *file_path = get_file(path, argv[2]);
	FILE *file = fopen(file_path, "w");
	uint8_t len = 0;
	size_t bytes_written;

	free(file_path);
	if (file == NULL)
	{
		(void)fprintf(stderr, "Failed to open array: %s\n", strerror(errno));

		return 1;
	}
	bytes_written = fwrite(&len, 1, sizeof(len), file);
	if (bytes_written != sizeof(len))
	{
		(void)fputs("Failed to write to array\n", stderr);

		return 1;
	}
	(void)fclose(file);

	return 0;
}

int
push_array(const char *path, char *argv[])
{
	char *file_path = get_file(path, argv[2]);
	FILE *file = fopen(file_path, "r");
	uint8_t len;
	size_t bytes_written;
	size_t bytes_read;
	int lock;
	long file_size;

	if (file == NULL)
	{
		(void)fputs("Must create array first\n", stderr);
		free(file_path);

		return 1;
	}

	(void)fclose(file);
	file = fopen(file_path, "rb+");
	(void)fseek(file, 0, SEEK_END);
	file_size = ftell(file);
	free(file_path);
	if (file == NULL)
	{
		(void)fprintf(stderr, "Failed to open array: %s\n", strerror(errno));

		return 1;
	}
	(void)ftruncate(fileno(file), file_size + (ssize_t)strlen(argv[3]) + 1);
	(void)fseek(file, file_size, SEEK_SET);
	lock = flock(fileno(file), LOCK_EX);
	if (lock == -1)
	{
		(void)fprintf(stderr, "Failed to lock array: %s\n", strerror(errno));
		goto rollback;
	}
	bytes_written = fwrite(&argv[3][0], 1, strlen(argv[3]) + 1, file);
	if (bytes_written != strlen(argv[3]) + 1)
	{
		(void)printf("Failed to write to array\n");
		goto unlock_rollback;
	}
	(void)fseek(file, 0, SEEK_SET);
	bytes_read = fread(&len, 1, sizeof(uint8_t), file);
	if (bytes_read != sizeof(len))
	{
		(void)printf("Failed to read from array\n");
		goto unlock_rollback;
	}
	len++;
	(void)fseek(file, 0, SEEK_SET);
	bytes_written = fwrite(&len, 1, sizeof(len), file);
	if (bytes_written != sizeof(len))
	{
		(void)printf("Failed to write to array\n");
		goto unlock_rollback;
	}
	(void)flock(fileno(file), LOCK_UN);
	(void)fclose(file);

	return 0;

	unlock_rollback:
		(void)flock(fileno(file), LOCK_UN);
	rollback:
		(void)ftruncate(fileno(file), file_size);
		(void)fclose(file);

		return 1;
}

int
get_array(const char *path, char *argv[])
{
	char *file_path = get_file(path, argv[2]);
	int fd = open(file_path, O_RDONLY);
	char *file;
	struct stat st;
	uint8_t len;
	int index = atoi(argv[3]);
	char *rd;
	int i;

	free(file_path);
	if (fd == -1)
	{
		(void)fprintf(stderr, "Failed to open array: %s\n", strerror(errno));

		return 1;
	}
	(void)fstat(fd, &st);
	file = mmap(NULL, st.st_size, PROT_READ, MAP_SHARED, fd, 0);
	if (file == MAP_FAILED)
	{
		(void)fprintf(stderr, "Failed to map array: %s\n", strerror(errno));

		return 1;
	}
	len = *(uint8_t *)file;
	if (index < 0 || index >= len)
	{
		(void)fputs("Index out of bounds\n", stderr);
		goto cleanup;
	}
	rd = &file[1];

	for (i = 0; i < index; i++)
		rd += strlen(rd) + 1;

	(void)printf("%s\n", rd);
	(void)munmap(file, st.st_size);
	close(fd);

	return 0;

	cleanup:
		(void)munmap(file, st.st_size);
		(void)close(fd);

		return 1;
}

int
set_array(const char *path, char *argv[])
{
	/* TODO: fix file format before implementing this */

	return 1;
}

int
array_len(const char *path, char *argv[])
{
	char *file_path = get_file(path, argv[2]);
	FILE *file = fopen(file_path, "r");
	uint8_t len;
	size_t bytes_read;

	free(file_path);
	if (file == NULL)
	{
		(void)fprintf(stderr, "Failed to open array: %s\n", strerror(errno));

		return 1;
	}

	bytes_read = fread(&len, 1, sizeof(uint8_t), file);
	if (bytes_read != sizeof(len))
	{
		(void)printf("Failed to read from array\n");
		(void)fclose(file);

		return 1;
	}

	(void)printf("%d\n", len);
	(void)fclose(file);

	return 0;
}

void
print_help(void)
{
	(void)puts("Shell Array Usage:\n");
	(void)puts("Create a new array:\t\tarray create <array name>");
	(void)puts("Push an element to an array:\tarray push <array name> <element>");
	(void)puts("Get an element from an array:\tarray get <array name> <index>");
	(void)puts("Get the length of an array:\tarray len <array name>");
}

int
main(int argc, char *argv[])
{
	const char *tmp_dir = getenv("XDG_RUNTIME_DIR");
	char *work_dir = NULL;
	char *file_path = NULL;
	enum program_state state;
	int ret = 0;

	if (!tmp_dir) tmp_dir = getenv("TMPDIR");
	if (!tmp_dir) tmp_dir = "/tmp";

	work_dir = create_working_dir(tmp_dir, "sh_array");
	if (work_dir == NULL)
	{
		(void)fputs("Failed to create working directory\n", stderr);
		ret = 1;

		goto leave;
	}

	state = determine_program_state(argc, argv);
	switch (state)
	{
		case INVALID:
			(void)fputs("Invalid program state\n", stderr);

			goto cleanup;
		case CREATE:
			ret = create_array(work_dir, argv);
			break;
		case PUSH:
			ret = push_array(work_dir, argv);
			break;
		case GET:
			ret = get_array(work_dir, argv);
			break;
		case SET:
			ret = set_array(work_dir, argv);
			break;
		case LEN:
			ret = array_len(work_dir, argv);
			break;
		case HELP:
			print_help();
			break;
	}

	cleanup:
		free(work_dir);

	leave:
		return ret;
}
