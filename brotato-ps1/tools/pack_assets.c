/*
 * pack_assets: empaqueta archivos .bin de un directorio en un archivo LZP
 * (el formato de archivo que liblzp descomprime en la PS1).
 *
 * Uso: pack_assets <dir_entrada> <salida.lzp> [verify]
 *
 * - Los nombres de entrada son los nombres base de los .bin (sin extensión,
 *   en minúsculas, máximo 15 caracteres).
 * - "verify" reabre el archivo resultante y valida cada entrada con las
 *   mismas funciones de liblzp que usará la consola (búsqueda + CRC + LZ77).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>

#include "lzp.h"

typedef struct {
	char name[16];
	char path[512];
	unsigned char *data;
	uint32_t size;
	unsigned char *packed;
	uint32_t packedSize;
	uint32_t crc;
	uint32_t offset;
} Entry;

static unsigned char *readFile(const char *path, uint32_t *size)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long len = ftell(f);
	fseek(f, 0, SEEK_SET);
	unsigned char *buf = (unsigned char *)malloc(len ? len : 1);
	if (!buf || fread(buf, 1, len, f) != (size_t)len) {
		fclose(f);
		free(buf);
		return NULL;
	}
	fclose(f);
	*size = (uint32_t)len;
	return buf;
}

static int cmpEntry(const void *a, const void *b)
{
	return strcmp(((const Entry *)a)->name, ((const Entry *)b)->name);
}

int main(int argc, char **argv)
{
	if (argc < 3) {
		fprintf(stderr, "uso: pack_assets <dir> <out.lzp> [verify] [--only p1,p2] [--skip p1,p2]\n");
		return 1;
	}
	const char *dirPath = argv[1];
	const char *outPath = argv[2];
	int verify = 0;
	const char *onlyList = NULL; /* empaqueta SOLO estos prefijos */
	const char *skipList = NULL; /* salta estos prefijos */
	for (int i = 3; i < argc; i++) {
		if (strcmp(argv[i], "verify") == 0) verify = 1;
		else if (strcmp(argv[i], "--only") == 0 && i + 1 < argc) onlyList = argv[++i];
		else if (strcmp(argv[i], "--skip") == 0 && i + 1 < argc) skipList = argv[++i];
		else {
			fprintf(stderr, "argumento desconocido: %s\n", argv[i]);
			return 1;
		}
	}

	DIR *dir = opendir(dirPath);
	if (!dir) {
		fprintf(stderr, "no se pudo abrir %s\n", dirPath);
		return 1;
	}

	Entry entries[512];
	int count = 0;
	struct dirent *ent;
	while ((ent = readdir(dir)) != NULL) {
		size_t len = strlen(ent->d_name);
		int is_bin = (len >= 4 && strcmp(ent->d_name + len - 4, ".bin") == 0);
		int is_vag = (len >= 4 && strcmp(ent->d_name + len - 4, ".vag") == 0);
		if (len < 4 || (!is_bin && !is_vag))
			continue;
		if (count >= 512) {
			fprintf(stderr, "demasiados archivos (max512)\n");
			closedir(dir);
			return 1;
		}
		Entry *e = &entries[count];
		if (len - 4 >= sizeof(e->name)) {
			fprintf(stderr, "nombre demasiado largo: %s (max 15)\n", ent->d_name);
			closedir(dir);
			return 1;
		}
		memset(e, 0, sizeof(*e));
		for (size_t i = 0; i < len - 4; i++) {
			char c = ent->d_name[i];
			e->name[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
		}
		/* filtro por prefijo (--only / --skip) */
		int pass = 1;
		if (onlyList) {
			pass = 0;
			for (const char *q = onlyList; q && *q;) {
				const char *comma = strchr(q, ',');
				size_t tl = comma ? (size_t)(comma - q) : strlen(q);
				if (strncmp(e->name, q, tl) == 0) { pass = 1; break; }
				q = comma ? comma + 1 : NULL;
			}
		}
		if (pass && skipList) {
			for (const char *q = skipList; q && *q;) {
				const char *comma = strchr(q, ',');
				size_t tl = comma ? (size_t)(comma - q) : strlen(q);
				if (strncmp(e->name, q, tl) == 0) { pass = 0; break; }
				q = comma ? comma + 1 : NULL;
			}
		}
		if (!pass) continue;
		snprintf(e->path, sizeof(e->path), "%s/%s", dirPath, ent->d_name);
		count++;
	}
	closedir(dir);
	/* El formato LZP de PSn00bSDK guarda numFiles en uint8: max255 por archivo. */
	if (count > 255) {
		fprintf(stderr, "error: %d archivos >255 (limite LZP); parte en dos archivos\n", count);
		return 1;
	}
	if (count == 0) {
		fprintf(stderr, "no hay archivos .bin/.vag en %s\n", dirPath);
		return 1;
	}
	qsort(entries, count, sizeof(Entry), cmpEntry);

	/* Comprimir cada archivo. lzCompress puede expandir un poco: holgura x2. */
	for (int i = 0; i < count; i++) {
		Entry *e = &entries[i];
		e->data = readFile(e->path, &e->size);
		if (!e->data) {
			fprintf(stderr, "no se pudo leer %s\n", e->path);
			return 1;
		}
		if (e->size == 0) {
			fprintf(stderr, "archivo vacío: %s\n", e->path);
			return 1;
		}
		e->packed = (unsigned char *)malloc(e->size * 2 + 1024);
		int packed = lzCompress(e->packed, e->data, e->size, LZP_COMPRESS_NORMAL);
		if (packed <= 0) {
			fprintf(stderr, "error al comprimir %s\n", e->name);
			return 1;
		}
		e->packedSize = (uint32_t)packed;
		e->crc = lzCRC32(e->packed, packed, LZP_CRC32_REMAINDER);
	}

	/* Escribir contenedor LZP: cabecera + entradas + datos. */
	uint32_t headerSize = (uint32_t)(sizeof(LZP_HEAD) + count * sizeof(LZP_FILE));
	uint32_t offset = headerSize;
	for (int i = 0; i < count; i++) {
		entries[i].offset = offset;
		offset += entries[i].packedSize;
	}

	FILE *out = fopen(outPath, "wb");
	if (!out) {
		fprintf(stderr, "no se pudo crear %s\n", outPath);
		return 1;
	}
	LZP_HEAD head;
	memcpy(head.id, "LZP", 3);
	head.numFiles = (uint8_t)count;
	fwrite(&head, sizeof(head), 1, out);
	for (int i = 0; i < count; i++) {
		LZP_FILE fe;
		memset(&fe, 0, sizeof(fe));
		strcpy(fe.fileName, entries[i].name);
		fe.crc = entries[i].crc;
		fe.fileSize = entries[i].size;
		fe.packedSize = entries[i].packedSize;
		fe.offset = entries[i].offset;
		fwrite(&fe, sizeof(fe), 1, out);
	}
	for (int i = 0; i < count; i++)
		fwrite(entries[i].packed, 1, entries[i].packedSize, out);
	fclose(out);

	uint32_t rawTotal = 0, packedTotal = 0;
	for (int i = 0; i < count; i++) {
		rawTotal += entries[i].size;
		packedTotal += entries[i].packedSize;
	}
	printf("empaquetados %d archivos: %u bytes -> %u bytes (%.1f%%)\n",
		count, rawTotal, packedTotal,
		rawTotal ? 100.0 * packedTotal / rawTotal : 0.0);

	int failures = 0;
	if (verify) {
		/* Releer con el mismo código que corre en la consola. */
		uint32_t archiveSize = 0;
		unsigned char *archive = readFile(outPath, &archiveSize);
		if (!archive) {
			fprintf(stderr, "verify: no se pudo reabrir %s\n", outPath);
			return 1;
		}
		const LZP_HEAD *lh = (const LZP_HEAD *)archive;
		if (strncmp(lh->id, "LZP", 3) != 0 || lh->numFiles != count) {
			fprintf(stderr, "verify: cabecera inválida\n");
			failures++;
		} else {
			for (int i = 0; i < count; i++) {
				int idx = lzpSearchFile(entries[i].name, lh);
				if (idx < 0) {
					fprintf(stderr, "verify: no se encontró %s\n", entries[i].name);
					failures++;
					continue;
				}
				unsigned char *outBuf = (unsigned char *)malloc(entries[i].size + 16);
				int n = lzpUnpackFile(outBuf, lh, idx);
				if (n != (int)entries[i].size) {
					fprintf(stderr, "verify: error al descomprimir %s (%d)\n",
						entries[i].name, n);
					failures++;
				} else if (memcmp(outBuf, entries[i].data, entries[i].size) != 0) {
					fprintf(stderr, "verify: datos distintos en %s\n", entries[i].name);
					failures++;
				}
				free(outBuf);
			}
		}
		free(archive);
		if (failures) {
			fprintf(stderr, "verify: FALLÓ con %d errores\n", failures);
			return 2;
		}
		printf("verify: OK (%d archivos correctos)\n", count);
	}

	for (int i = 0; i < count; i++) {
		free(entries[i].data);
		free(entries[i].packed);
	}
	return failures ? 2 : 0;
}
