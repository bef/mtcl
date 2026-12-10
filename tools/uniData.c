/*
 * uniData.c --
 *
 *	Generates generic/tclUniData.c: the general category and the simple
 *	upper, lower and title case mappings of every Unicode code point, taken
 *	from the bundled utf8proc, as a compact three-level table. The core uses
 *	it instead of utf8proc when it is built with TCL_MOD_UNICODE (utf8proc
 *	then lives in the package tcl::unicode).
 *
 *	The table is checked against utf8proc for every code point before
 *	anything is written, so it gives the same results by construction.
 *	Regenerate it whenever utf8proc is updated:
 *
 *	    cc -O2 -DUTF8PROC_STATIC -Iutf8proc -o uniData \
 *		    tools/uniData.c utf8proc/utf8proc.c
 *	    ./uniData > generic/tclUniData.c
 *
 *	(run in the top directory of the Tcl sources).
 *
 * Copyright © 2026 The Tcl Core Team.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "utf8proc.h"

#define NUM_CHARS 0x110000

/*
 * One group per distinct combination of category and case offsets.
 */

typedef struct {
    int category, upper, lower, title;
} Group;

#define MAX_GROUPS 256		/* Group index is one byte. */
#define DELTA_BITS 8		/* Bits per case offset index. */
#define MAX_DELTAS (1 << DELTA_BITS)

static Group groups[MAX_GROUPS];
static int numGroups;
static int deltas[MAX_DELTAS];
static int numDeltas;
static unsigned char groupOf[NUM_CHARS];

/*
 * A layout: code point >> (blockBits + pageBits) indexes the block map, which
 * gives a block; a block holds 1 << blockBits page numbers; a page holds
 * 1 << pageBits group numbers.
 */

typedef struct {
    int blockBits, pageBits;
    int numPages, numBlocks;
    int *pageStart;		/* First code point of each distinct page. */
    int *pageOf;		/* Page number per page-sized chunk. */
    int *blockStart;		/* First chunk of each distinct block. */
    int *blockOf;		/* Block number per block-sized chunk. */
    long size;
} Layout;

static int
DeltaIndex(
    int delta)
{
    int i;

    for (i = 0; i < numDeltas; i++) {
	if (deltas[i] == delta) {
	    return i;
	}
    }
    if (numDeltas == MAX_DELTAS) {
	fprintf(stderr, "uniData: more than %d case offsets\n", MAX_DELTAS);
	exit(1);
    }
    deltas[numDeltas] = delta;
    return numDeltas++;
}

static int
ElementSize(
    int count)
{
    return count > 256 ? 2 : 1;
}

static void
MakeLayout(
    Layout *lay,
    int blockBits,
    int pageBits)
{
    int pageSize = 1 << pageBits, blockSize = 1 << blockBits;
    int numChunks = NUM_CHARS >> pageBits;
    int numBlockChunks = numChunks >> blockBits;
    int c, j;

    lay->blockBits = blockBits;
    lay->pageBits = pageBits;
    lay->pageStart = malloc(sizeof(int) * numChunks);
    lay->pageOf = malloc(sizeof(int) * numChunks);
    lay->blockStart = malloc(sizeof(int) * numBlockChunks);
    lay->blockOf = malloc(sizeof(int) * numBlockChunks);
    lay->numPages = 0;
    for (c = 0; c < numChunks; c++) {
	for (j = 0; j < lay->numPages; j++) {
	    if (!memcmp(groupOf + lay->pageStart[j], groupOf + c * pageSize,
		    pageSize)) {
		break;
	    }
	}
	if (j == lay->numPages) {
	    lay->pageStart[lay->numPages++] = c * pageSize;
	}
	lay->pageOf[c] = j;
    }
    lay->numBlocks = 0;
    for (c = 0; c < numBlockChunks; c++) {
	for (j = 0; j < lay->numBlocks; j++) {
	    if (!memcmp(lay->pageOf + lay->blockStart[j],
		    lay->pageOf + c * blockSize, sizeof(int) * blockSize)) {
		break;
	    }
	}
	if (j == lay->numBlocks) {
	    lay->blockStart[lay->numBlocks++] = c * blockSize;
	}
	lay->blockOf[c] = j;
    }
    lay->size = (long) numBlockChunks * ElementSize(lay->numBlocks)
	    + (long) lay->numBlocks * blockSize * ElementSize(lay->numPages)
	    + (long) lay->numPages * pageSize
	    + (long) numGroups * 4 + (long) numDeltas * 4;
}

static void
FreeLayout(
    Layout *lay)
{
    free(lay->pageStart);
    free(lay->pageOf);
    free(lay->blockStart);
    free(lay->blockOf);
}

/*
 * Looks a code point up the way the generated code does.
 */

static int
Lookup(
    const Layout *lay,
    int ch)
{
    int chunk = ch >> lay->pageBits;
    int block = lay->blockOf[chunk >> lay->blockBits];
    int page = lay->pageOf[lay->blockStart[block]
	    + (chunk & ((1 << lay->blockBits) - 1))];

    return groupOf[lay->pageStart[page] + (ch & ((1 << lay->pageBits) - 1))];
}

static void
PrintArray(
    const char *type,
    const char *name,
    const int *values,
    int count)
{
    int i;

    printf("static const %s %s[] = {", type, name);
    for (i = 0; i < count; i++) {
	printf("%s%d%s", (i % 16) ? "" : "\n    ", values[i],
		(i + 1 < count) ? ", " : "");
    }
    printf("\n};\n\n");
}

static const char *
ElementType(
    int count)
{
    return count > 256 ? "unsigned short" : "unsigned char";
}

int
main(void)
{
    Layout best, lay;
    int ch, i, b, p;

    /*
     * Group 0 is the one of code points beyond U+10FFFF: unassigned, mapped
     * to themselves.
     */

    groups[0].category = UTF8PROC_CATEGORY_CN;
    numGroups = 1;
    for (ch = 0; ch < NUM_CHARS; ch++) {
	Group g;

	g.category = utf8proc_category(ch);
	g.upper = utf8proc_toupper(ch) - ch;
	g.lower = utf8proc_tolower(ch) - ch;
	g.title = utf8proc_totitle(ch) - ch;
	for (i = 0; i < numGroups; i++) {
	    if (!memcmp(&groups[i], &g, sizeof(Group))) {
		break;
	    }
	}
	if (i == numGroups) {
	    if (numGroups == MAX_GROUPS) {
		fprintf(stderr, "uniData: more than %d groups\n", MAX_GROUPS);
		return 1;
	    }
	    groups[numGroups++] = g;
	}
	groupOf[ch] = (unsigned char) i;
    }
    for (i = 0; i < numGroups; i++) {
	if (groups[i].category > 31) {
	    fprintf(stderr, "uniData: category %d needs more than 5 bits\n",
		    groups[i].category);
	    return 1;
	}
	(void) DeltaIndex(groups[i].upper);
	(void) DeltaIndex(groups[i].lower);
	(void) DeltaIndex(groups[i].title);
    }

    best.size = -1;
    for (p = 3; p <= 9; p++) {
	for (b = 2; b <= 9; b++) {
	    MakeLayout(&lay, b, p);
	    if (best.size < 0 || lay.size < best.size) {
		if (best.size >= 0) {
		    FreeLayout(&best);
		}
		best = lay;
	    } else {
		FreeLayout(&lay);
	    }
	}
    }

    /*
     * Check every code point before writing anything.
     */

    for (ch = 0; ch < NUM_CHARS; ch++) {
	const Group *g = &groups[Lookup(&best, ch)];

	if (g->category != utf8proc_category(ch)
		|| ch + g->upper != utf8proc_toupper(ch)
		|| ch + g->lower != utf8proc_tolower(ch)
		|| ch + g->title != utf8proc_totitle(ch)) {
	    fprintf(stderr, "uniData: table differs from utf8proc at U+%04X\n",
		    ch);
	    return 1;
	}
    }

    printf("/*\n"
	    " * tclUniData.c --\n"
	    " *\n"
	    " *\tGeneral category and simple case mappings of every Unicode code\n"
	    " *\tpoint (Unicode %s, from utf8proc %d.%d.%d), for builds with\n"
	    " *\tTCL_MOD_UNICODE. Included by tclUtf.c.\n"
	    " *\n"
	    " *\tGENERATED by tools/uniData.c, DO NOT EDIT. %ld bytes of tables.\n"
	    " *\n"
	    " * Copyright © 2026 The Tcl Core Team.\n"
	    " *\n"
	    " * See the file \"license.terms\" for information on usage and\n"
	    " * redistribution of this file, and for a DISCLAIMER OF ALL WARRANTIES.\n"
	    " */\n\n",
	    utf8proc_unicode_version(), UTF8PROC_VERSION_MAJOR,
	    UTF8PROC_VERSION_MINOR, UTF8PROC_VERSION_PATCH, best.size);
    printf("#define UNI_PAGE_BITS %d\n#define UNI_BLOCK_BITS %d\n\n",
	    best.pageBits, best.blockBits);
    {
	int numBlockChunks = (NUM_CHARS >> best.pageBits) >> best.blockBits;
	int blockSize = 1 << best.blockBits, pageSize = 1 << best.pageBits;
	int *values = malloc(sizeof(int)
		* (NUM_CHARS > best.numBlocks * blockSize
		? NUM_CHARS : best.numBlocks * blockSize));

	printf("/* Block number per 0x%X code points. */\n",
		1 << (best.pageBits + best.blockBits));
	PrintArray(ElementType(best.numBlocks), "uniBlockMap", best.blockOf,
		numBlockChunks);
	for (i = 0; i < best.numBlocks; i++) {
	    memcpy(values + i * blockSize,
		    best.pageOf + best.blockStart[i], sizeof(int) * blockSize);
	}
	printf("/* Page numbers, %d per block. */\n", blockSize);
	PrintArray(ElementType(best.numPages), "uniPageMap", values,
		best.numBlocks * blockSize);
	for (i = 0; i < best.numPages; i++) {
	    for (ch = 0; ch < pageSize; ch++) {
		values[i * pageSize + ch] = groupOf[best.pageStart[i] + ch];
	    }
	}
	printf("/* Group numbers, %d per page. */\n", pageSize);
	PrintArray("unsigned char", "uniGroups", values,
		best.numPages * pageSize);
	for (i = 0; i < numGroups; i++) {
	    values[i] = groups[i].category
		    | DeltaIndex(groups[i].upper) << 5
		    | DeltaIndex(groups[i].lower) << (5 + DELTA_BITS)
		    | DeltaIndex(groups[i].title) << (5 + 2 * DELTA_BITS);
	}
	printf("/*\n * Per group: bits 0-4 the category (utf8proc_category_t), then\n"
		" * the indexes into uniDeltas of the upper, lower and title case\n"
		" * offsets, %d bits each.\n */\n", DELTA_BITS);
	PrintArray("int", "uniGroupMap", values, numGroups);
	printf("/* Case offsets. */\n");
	PrintArray("int", "uniDeltas", deltas, numDeltas);
	free(values);
    }
    printf("/*\n"
	    " * The group of a code point; code points beyond U+10FFFF are\n"
	    " * unassigned and map to themselves, as in utf8proc.\n"
	    " */\n\n"
	    "static inline int\n"
	    "TclUniGroup(\n"
	    "    int ch)\n"
	    "{\n"
	    "    int chunk;\n"
	    "\n"
	    "    if ((unsigned) ch >= 0x%X) {\n"
	    "\treturn uniGroupMap[0];\n"
	    "    }\n"
	    "    chunk = ch >> UNI_PAGE_BITS;\n"
	    "    return uniGroupMap[uniGroups[(uniPageMap[\n"
	    "\t    (uniBlockMap[chunk >> UNI_BLOCK_BITS] << UNI_BLOCK_BITS)\n"
	    "\t    + (chunk & ((1 << UNI_BLOCK_BITS) - 1))] << UNI_PAGE_BITS)\n"
	    "\t    + (ch & ((1 << UNI_PAGE_BITS) - 1))]];\n"
	    "}\n\n"
	    "#define TclUniCategory(ch)\t(TclUniGroup(ch) & 0x1F)\n"
	    "#define TclUniDelta(ch, shift) \\\n"
	    "    uniDeltas[(TclUniGroup(ch) >> (shift)) & 0x%X]\n"
	    "#define TclUniToUpper(ch)\t((ch) + TclUniDelta(ch, 5))\n"
	    "#define TclUniToLower(ch)\t((ch) + TclUniDelta(ch, %d))\n"
	    "#define TclUniToTitle(ch)\t((ch) + TclUniDelta(ch, %d))\n",
	    NUM_CHARS, MAX_DELTAS - 1, 5 + DELTA_BITS, 5 + 2 * DELTA_BITS);
    return 0;
}
