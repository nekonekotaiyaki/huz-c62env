//--------------------------------------------------------------------------------------------------
// File		: fsdir.c
// Desc		: ディレクトリの項目と、ファイル名
//
// 【項目】32バイト。+0 主ファイル名の先頭8文字、+8 拡張子(3)、+11 属性(1)、+12 主ファイル名の続き10文字、
//         +22 日時(4)、+26 先頭のクラスター(2)、+28 大きさ(4)
// 余りは、先頭の8文字と拡張子が空白、続きの10文字が 0。MS-DOS の 8.3 の名前と、同じ形になる
// 主ファイル名と拡張子は、最初の '.' で分ける（"A.B.C" の拡張子は "B.C"）。主ファイル名は、なくてもよい（".DAT"）
// ここまでは、実機で書いたファイルで確かめた。使える文字も、実機に合わせた。FILELIB.TXT の一覧にない '-'、'+'、空白も使える
// 【CAUTION】
//   - 使えない文字を、制御文字とワイルドカードだけにした。実機で、ほかに使えないものがあるかは、試していない
//   - 空白を含む名前は、検索でも、そのまま返す。実機では、最初の空白から後ろが、なくなる
//--------------------------------------------------------------------------------------------------
#include "fsys.h"

#define	ENTRY_EXT			(8)
#define	ENTRY_MAIN2			(12)
#define	ENTRY_MAIN1_SIZE	(8)
#define	ENTRY_MAIN2_SIZE	(10)

#define	NAME_END			(0x00)		// ここから後ろに、項目はない
#define	NAME_DELETED		(0xE5)
#define	NAME_E5				(0x05)		// 名前の1文字目が、本当に E5H のとき

#define	IS_KANJI1(c)		((((c) >= 0x81) && ((c) <= 0x9F)) || (((c) >= 0xE0) && ((c) <= 0xFC)))

static int IsNameChar(int c);
static int CopyName(unsigned char *out, const unsigned char *name, int size, int max);
static int FindPlace(FSDRIVE *drive, int dir, int index, FSPLACE *place);
static int MatchPart(const unsigned char *pattern, int patternSize, const unsigned char *name, int nameSize);

//--------------------------------------------------------------------------------------------------
// IsNameChar
// Desc		: 名前に使える文字か（漢字は、呼ぶ側で調べる）
// Param	: 文字
// Return	: 0 以外なら、使える
//--------------------------------------------------------------------------------------------------
static int IsNameChar(int c)
{
	return ((c >= 0x20) && (c != 0x7F) && (c != '*') && (c != '?') && (c != '/'));
}
//--------------------------------------------------------------------------------------------------
// CopyName
// Desc		: 名前の一部を写して、余りを空白にする
// Param	: 格納先
//			: 名前
//			: 長さ
//			: 格納先の大きさ
// Return	: 0。使えない文字があれば、FSERR_NAME
//--------------------------------------------------------------------------------------------------
static int CopyName(unsigned char *out, const unsigned char *name, int size, int max)
{
	int i;

	for (i = 0; i < size; i++) {
		if (IS_KANJI1(name[i])) {
			if ((i + 1 >= size) || (name[i + 1] < 0x40)) {
				return (FSERR_NAME);
			}
			out[i] = name[i];
			i++;
		}
		else if (!IsNameChar(name[i])) {
			return (FSERR_NAME);
		}
		out[i] = name[i];
	}
	for (; i < max; i++) {
		out[i] = ' ';
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsMakeKey
// Desc		: 名前の文字列を、比べるための形にする
// Param	: 名前（パスを含まない）
//			: 格納先（FS_KEY バイト）
// Return	: 0。使えない名前なら、エラー
//--------------------------------------------------------------------------------------------------
int fsMakeKey(const unsigned char *name, unsigned char *key)
{
	int length;
	int dot;
	int extension;
	int result;

	dot = -1;
	for (length = 0; name[length] != 0; length++) {
		if ((name[length] == '.') && (dot < 0)) {
			dot = length;
		}
	}
	extension = 0;
	if (dot >= 0) {
		extension = length - dot - 1;
		length = dot;
	}
	if ((length == 0) && (extension == 0)) {
		return (FSERR_NAME);
	}
	if (length > FS_NAME_MAIN) {
		return (FSERR_NAME_LONG);
	}
	if (extension > FS_NAME_EXT) {
		return (FSERR_EXT_LONG);
	}
	result = CopyName(key, name, length, FS_NAME_MAIN);
	if (result == 0) {
		result = CopyName(key + FS_NAME_MAIN, name + dot + 1, extension, FS_NAME_EXT);
	}
	return (result);
}
//--------------------------------------------------------------------------------------------------
// fsEntryKey
// Desc		: 項目の名前を、比べるための形にする
// Param	: 項目
//			: 格納先（FS_KEY バイト）
// Return	: なし
//--------------------------------------------------------------------------------------------------
void fsEntryKey(const unsigned char *entry, unsigned char *key)
{
	int i;

	for (i = 0; i < ENTRY_MAIN1_SIZE; i++) {
		key[i] = entry[i];
	}
	if (key[0] == NAME_E5) {
		key[0] = NAME_DELETED;
	}
	for (i = 0; i < ENTRY_MAIN2_SIZE; i++) {
		key[ENTRY_MAIN1_SIZE + i] = entry[ENTRY_MAIN2 + i];
	}
	for (i = 0; i < FS_NAME_EXT; i++) {
		key[FS_NAME_MAIN + i] = entry[ENTRY_EXT + i];
	}
	for (i = 0; i < FS_KEY; i++) {
		if (key[i] == 0) {
			key[i] = ' ';
		}
	}
}
//--------------------------------------------------------------------------------------------------
// fsEntryName
// Desc		: 項目の名前を、文字列にする
// Param	: 項目
//			: 格納先（FS_NAME_STR バイト）
// Return	: なし
//--------------------------------------------------------------------------------------------------
void fsEntryName(const unsigned char *entry, unsigned char *name)
{
	unsigned char key[FS_KEY];
	int length;
	int out;
	int i;

	fsEntryKey(entry, key);
	length = FS_NAME_MAIN;
	while ((length > 0) && (key[length - 1] == ' ')) {
		length--;
	}
	out = 0;
	for (i = 0; i < length; i++) {
		name[out++] = key[i];
	}
	length = FS_NAME_EXT;
	while ((length > 0) && (key[FS_NAME_MAIN + length - 1] == ' ')) {
		length--;
	}
	if (length > 0) {
		name[out++] = '.';
		for (i = 0; i < length; i++) {
			name[out++] = key[FS_NAME_MAIN + i];
		}
	}
	name[out] = 0;
}
//--------------------------------------------------------------------------------------------------
// fsEntrySetKey
// Desc		: 項目の名前を書き換える
// Param	: 項目
//			: 比べるための形の名前
// Return	: なし
//--------------------------------------------------------------------------------------------------
void fsEntrySetKey(unsigned char *entry, const unsigned char *key)
{
	int i;

	for (i = 0; i < ENTRY_MAIN1_SIZE; i++) {
		entry[i] = key[i];
	}
	if (entry[0] == NAME_DELETED) {
		entry[0] = NAME_E5;
	}
	for (i = 0; i < FS_NAME_EXT; i++) {
		entry[ENTRY_EXT + i] = key[FS_NAME_MAIN + i];
	}
	for (i = 0; i < ENTRY_MAIN2_SIZE; i++) {
		entry[ENTRY_MAIN2 + i] = (key[ENTRY_MAIN1_SIZE + i] == ' ') ? 0 : key[ENTRY_MAIN1_SIZE + i];
	}
}

//--------------------------------------------------------------------------------------------------
// FindPlace
// Desc		: ディレクトリの、何番目かの項目の場所
// Param	: デバイス
//			: ディレクトリの先頭のクラスター。ルートは 0
//			: 番号
//			: 場所の格納先
// Return	: 0。ディレクトリの終わりを超えたら 1。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int FindPlace(FSDRIVE *drive, int dir, int index, FSPLACE *place)
{
	int sector;
	int count;

	sector = index / FS_ENTRY_PER_SEC;
	place->offset = (index % FS_ENTRY_PER_SEC) * FS_ENTRY;
	if (dir == 0) {
		place->sector = drive->param.dirTop + sector;
		return ((sector < (int)drive->param.dirLength) ? 0 : 1);
	}
	for (count = sector >> drive->param.clusterShift; count > 0; count--) {
		dir = fsFatNext(drive, dir);
		if (dir <= 0) {
			return ((dir == 0) ? 1 : dir);
		}
	}
	place->sector = fsClusterSector(drive, dir) + (sector & (drive->param.cluster - 1));
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsDirRead
// Desc		: ディレクトリの、何番目かの項目を読む
// Param	: デバイス
//			: ディレクトリの先頭のクラスター。ルートは 0
//			: 番号
//			: 項目の格納先（FS_ENTRY バイト）
//			: 場所の格納先
// Return	: 0。消した項目なら 2、使ったことのない項目なら 1、ディレクトリの終わりを超えたら FSERR_NO_FILE。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsDirRead(FSDRIVE *drive, int dir, int index, unsigned char *entry, FSPLACE *place)
{
	int result;
	int i;

	result = FindPlace(drive, dir, index, place);
	if (result != 0) {
		return ((result > 0) ? FSERR_NO_FILE : result);
	}
	result = fsLoad(drive, place->sector);
	if (result != 0) {
		return (result);
	}
	for (i = 0; i < FS_ENTRY; i++) {
		entry[i] = drive->cache[place->offset + i];
	}
	if (entry[0] == NAME_END) {
		return (1);
	}
	return ((entry[0] == NAME_DELETED) ? 2 : 0);
}
//--------------------------------------------------------------------------------------------------
// fsDirFind
// Desc		: 名前の一致する項目を探す。ボリューム名は、探さない
// Param	: デバイス
//			: ディレクトリの先頭のクラスター。ルートは 0
//			: 比べるための形の名前
//			: 項目の格納先
//			: 場所の格納先
// Return	: 0。なければ FSERR_NO_FILE。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsDirFind(FSDRIVE *drive, int dir, const unsigned char *key, unsigned char *entry, FSPLACE *place)
{
	unsigned char other[FS_KEY];
	int result;
	int index;
	int i;

	for (index = 0; ; index++) {
		result = fsDirRead(drive, dir, index, entry, place);
		if (result == 1) {
			return (FSERR_NO_FILE);
		}
		if (result < 0) {
			return (result);
		}
		if ((result != 0) || ((entry[FSENT_ATTR] & FSATTR_VOLUME) != 0)) {
			continue;
		}
		fsEntryKey(entry, other);
		for (i = 0; (i < FS_KEY) && (key[i] == other[i]); i++) {
		}
		if (i == FS_KEY) {
			return (0);
		}
	}
}
//--------------------------------------------------------------------------------------------------
// fsDirAdd
// Desc		: 項目を足す。ルートのほかは、いっぱいなら広げる
// Param	: デバイス
//			: ディレクトリの先頭のクラスター。ルートは 0
//			: 項目
//			: 場所の格納先
// Return	: 0。ルートがいっぱいなら FSERR_DIR_FULL。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsDirAdd(FSDRIVE *drive, int dir, const unsigned char *entry, FSPLACE *place)
{
	unsigned char old[FS_ENTRY];
	unsigned long sector;
	int cluster;
	int last;
	int result;
	int index;

	for (index = 0; ; index++) {
		result = fsDirRead(drive, dir, index, old, place);
		if (result > 0) {
			return (fsDirWrite(drive, place, entry));
		}
		if (result == FSERR_NO_FILE) {
			break;
		}
		if (result < 0) {
			return (result);
		}
	}
	if (dir == 0) {
		return (FSERR_DIR_FULL);
	}

	// クラスターを1つ足す
	last = dir;
	for (;;) {
		cluster = fsFatNext(drive, last);
		if (cluster < 0) {
			return (cluster);
		}
		if (cluster == 0) {
			break;
		}
		last = cluster;
	}
	cluster = fsFatAlloc(drive, last);
	if (cluster < 0) {
		return (cluster);
	}
	sector = fsClusterSector(drive, cluster);
	for (index = 0; index < (int)drive->param.cluster; index++) {
		drive->cacheSector = sector + index;
		fsClear(drive->cache, FS_SECTOR);
		result = fsStore(drive);
		if (result != 0) {
			return (result);
		}
	}
	place->sector = sector;
	place->offset = 0;
	return (fsDirWrite(drive, place, entry));
}
//--------------------------------------------------------------------------------------------------
// fsDirWrite
// Desc		: 項目を書く
// Param	: デバイス
//			: 場所
//			: 項目。0 なら、消す
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsDirWrite(FSDRIVE *drive, const FSPLACE *place, const unsigned char *entry)
{
	int result;
	int i;

	result = fsLoad(drive, place->sector);
	if (result != 0) {
		return (result);
	}
	if (entry == 0) {
		drive->cache[place->offset] = NAME_DELETED;
	}
	else {
		for (i = 0; i < FS_ENTRY; i++) {
			drive->cache[place->offset + i] = entry[i];
		}
	}
	return (fsStore(drive));
}

//--------------------------------------------------------------------------------------------------
// MatchPart
// Desc		: 主ファイル名か拡張子が、ワイルドカードと一致するか。'?' は、文字がなくてもよい（MS-DOS と同じ）
// Param	: ワイルドカード
//			: その長さ
//			: 名前
//			: その長さ
// Return	: 0 以外なら、一致
//--------------------------------------------------------------------------------------------------
static int MatchPart(const unsigned char *pattern, int patternSize, const unsigned char *name, int nameSize)
{
	int star;
	int back;
	int p;
	int n;

	star = -1;
	back = 0;
	p = 0;
	n = 0;
	while (n < nameSize) {
		if ((p < patternSize) && (pattern[p] == '*')) {
			star = p++;
			back = n;
		}
		else if ((p < patternSize) && ((pattern[p] == '?') || (pattern[p] == name[n]))) {
			p++;
			n++;
		}
		else if (star >= 0) {
			p = star + 1;
			n = ++back;
		}
		else {
			return (0);
		}
	}
	while ((p < patternSize) && ((pattern[p] == '*') || (pattern[p] == '?'))) {
		p++;
	}
	return (p == patternSize);
}
//--------------------------------------------------------------------------------------------------
// fsMatch
// Desc		: 名前が、ワイルドカードと一致するか
// Param	: ワイルドカード（* と ?）。"*" だけだと、拡張子のない名前だけに一致する（実機。MS-DOS と同じ）
//			: 名前
// Return	: 0 以外なら、一致
//--------------------------------------------------------------------------------------------------
int fsMatch(const unsigned char *pattern, const unsigned char *name)
{
	int patternMain;
	int patternSize;
	int nameMain;
	int nameSize;

	patternMain = -1;
	for (patternSize = 0; pattern[patternSize] != 0; patternSize++) {
		if ((pattern[patternSize] == '.') && (patternMain < 0)) {
			patternMain = patternSize;
		}
	}
	nameMain = -1;
	for (nameSize = 0; name[nameSize] != 0; nameSize++) {
		if ((name[nameSize] == '.') && (nameMain < 0)) {
			nameMain = nameSize;
		}
	}

	// "." と ".." は、全体を主ファイル名とみなす
	if ((name[0] == '.') && ((name[1] == 0) || (name[1] == '.'))) {
		nameMain = -1;
	}
	if (!MatchPart(pattern, (patternMain >= 0) ? patternMain : patternSize, name, (nameMain >= 0) ? nameMain : nameSize)) {
		return (0);
	}
	if (patternMain < 0) {
		return (nameMain < 0);
	}
	if (nameMain < 0) {
		nameMain = nameSize - 1;	// 拡張子なし
	}
	return (MatchPart(pattern + patternMain + 1, patternSize - patternMain - 1, name + nameMain + 1, nameSize - nameMain - 1));
}
