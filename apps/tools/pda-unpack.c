/* Extract game data to a private staging directory. No links or devices. */
#include <archive.h>
#include <archive_entry.h>
#include <err.h>
#include <string.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	struct archive *a;
	struct archive_entry *e;
	int rc;

	if (argc != 3)
		errx(1, "usage: pda-unpack archive directory");
	a = archive_read_new();
	archive_read_support_filter_gzip(a);
	archive_read_support_format_tar(a);
	if (archive_read_open_filename(a, argv[1], 32768) != ARCHIVE_OK)
		errx(1, "%s", archive_error_string(a));
	if (chdir(argv[2]))
		err(1, "%s", argv[2]);
	while ((rc = archive_read_next_header(a, &e)) == ARCHIVE_OK) {
		const char *name = archive_entry_pathname(e);
		const char *fo = "fallout1/data/savegame";
		int type = archive_entry_filetype(e);

		if (!name || archive_entry_hardlink(e) || archive_entry_symlink(e) ||
		    (type != AE_IFREG && type != AE_IFDIR) ||
		    (strcmp(name, "saves") && strncmp(name, "saves/", 6) &&
		    strcmp(name, fo) && strncmp(name, "fallout1/data/savegame/", strlen(fo)+1)))
			errx(1, "unexpected save archive entry");
		archive_entry_set_perm(e, type == AE_IFDIR ? 0700 : 0600);
		if (archive_read_extract(a, e, ARCHIVE_EXTRACT_SECURE_NODOTDOT |
		    ARCHIVE_EXTRACT_SECURE_SYMLINKS | ARCHIVE_EXTRACT_NO_OVERWRITE) != ARCHIVE_OK)
			errx(1, "%s", archive_error_string(a));
	}
	if (rc != ARCHIVE_EOF || archive_read_close(a) != ARCHIVE_OK)
		errx(1, "incomplete archive");
	return archive_read_free(a) != ARCHIVE_OK;
}
