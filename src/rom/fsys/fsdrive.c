//--------------------------------------------------------------------------------------------------
// File		: fsdrive.c
// Desc		: バックアップメモリの、セクターの読み書きと、初期化
//
// 【先頭のセクター】数値は下位が先。先頭の3バイト（24 8A DF）と印（PCFXSram、PCFXCard）、大きさごとの値は、
// FXDB が作るファイルと、実機で書いたファイルで確かめた
//     +0   24 8A DF        +11  1セクターのバイト数(2)      +21  メディア(1) F9
//     +3   印(8)           +13  1クラスターのセクター数(1)  +22  FAT のセクター数(2)
//                          +14  先頭の予約セクター数(2)     +24  1トラックのセクター数(2)、+26 ヘッド数(2)
//                          +16  FAT の数(1)                 +28  隠しセクター数(4)
//                          +17  ルートの項目数(2)           +32  全セクター数(4)。+19 が 0 のとき
//                          +19  全セクター数(2)
// 【CAUTION】
//   - 初期化済みかは、値がおかしくないかだけで決める（先頭の3バイトと印は見ない）
//   - 64KB は、FXDB にはあるが、FILELIB.TXT にはない
//   - 読み書きの失敗で返すエラーの番号は、FSYS.H の名前から選んだ
//--------------------------------------------------------------------------------------------------
#include "fsys.h"

#define	SEEK_TOP			(0)
#define	SEEK_LAST			(2)

#define	BOOT_ID				(3)
#define	BOOT_ID_SIZE		(8)
#define	BOOT_SECTOR_SIZE	(11)
#define	BOOT_CLUSTER		(13)
#define	BOOT_RESERVED		(14)
#define	BOOT_FAT_COUNT		(16)
#define	BOOT_DIR_ENTRIES	(17)
#define	BOOT_SECTORS		(19)
#define	BOOT_MEDIA			(21)
#define	BOOT_FAT_LENGTH		(22)
#define	BOOT_TRACK_SECTORS	(24)
#define	BOOT_HEADS			(26)
#define	BOOT_HIDDEN			(28)
#define	BOOT_SECTORS_LONG	(32)

#define	FAT12_CLUSTER_MAX	(4086)		// クラスターの数が、これより多ければ、FAT は16ビット

// 大きさごとの形。1セクター128バイト、予約1、FAT 1つは共通
typedef struct {
	unsigned long	sectors;
	unsigned short	dirEntries;
	unsigned char	cluster;
	unsigned char	fatLength;
} FSSHAPE;
static const FSSHAPE sShape[] = {
	{   256,  64, 1,   3 },		// 32KB
	{   512, 136, 1,   6 },		// 64KB
	{  1024, 252, 1,  12 },		// 128KB
	{  2048, 256, 1,  23 },		// 256KB
	{  4096, 256, 1,  47 },		// 512KB
	{  8192, 260, 1, 126 },		// 1MB
	{ 16384, 256, 2, 127 },		// 2MB
	{ 32768, 252, 4, 128 },		// 4MB
	{ 65536, 252, 8, 128 }		// 8MB
};
#define	SHAPE_COUNT			((int)(sizeof(sShape) / sizeof(sShape[0])))

static const unsigned char sBootMark[] = { 0x24, 0x8A, 0xDF };
static const char *const sBootId[FS_DRIVE_COUNT] = { "PCFXSram", "PCFXCard" };

static int Transfer(FSDRIVE *drive, unsigned long sector, unsigned char *buf, int isWrite);
static int AskTrap(FSDRIVE *drive, int function, int error);
static int ParseBoot(const unsigned char *boot, FSBPB *bpb);
static int ApplyParam(FSDRIVE *drive, const FSBPB *bpb);

//--------------------------------------------------------------------------------------------------
// fsClear
// Desc		: 0 で埋める
// Param	: 場所
//			: バイト数
// Return	: なし
//--------------------------------------------------------------------------------------------------
void fsClear(unsigned char *p, int size)
{
	while (size > 0) {
		*p++ = 0;
		size--;
	}
}
//--------------------------------------------------------------------------------------------------
// fsGet16
// Desc		: 下位が先の2バイトを読む
// Param	: 場所
// Return	: 値
//--------------------------------------------------------------------------------------------------
int fsGet16(const unsigned char *p)
{
	return ((int)p[0] | ((int)p[1] << 8));
}
//--------------------------------------------------------------------------------------------------
// fsGet32
// Desc		: 下位が先の4バイトを読む
// Param	: 場所
// Return	: 値
//--------------------------------------------------------------------------------------------------
unsigned long fsGet32(const unsigned char *p)
{
	return ((unsigned long)fsGet16(p) | ((unsigned long)fsGet16(p + 2) << 16));
}
//--------------------------------------------------------------------------------------------------
// fsPut16
// Desc		: 下位が先の2バイトを書く
// Param	: 場所
//			: 値
// Return	: なし
//--------------------------------------------------------------------------------------------------
void fsPut16(unsigned char *p, int value)
{
	p[0] = (unsigned char)(value & 0xFF);
	p[1] = (unsigned char)((value >> 8) & 0xFF);
}
//--------------------------------------------------------------------------------------------------
// fsPut32
// Desc		: 下位が先の4バイトを書く
// Param	: 場所
//			: 値
// Return	: なし
//--------------------------------------------------------------------------------------------------
void fsPut32(unsigned char *p, unsigned long value)
{
	fsPut16(p, (int)(value & 0xFFFF));
	fsPut16(p + 2, (int)((value >> 16) & 0xFFFF));
}

//--------------------------------------------------------------------------------------------------
// Transfer
// Desc		: 1セクターを、ホストのファイルとやり取りする
// Param	: デバイス
//			: セクター
//			: データ
//			: 0 以外なら、書く
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int Transfer(FSDRIVE *drive, unsigned long sector, unsigned char *buf, int isWrite)
{
	long pos;
	long size;

	pos = (long)(sector << FS_SECTOR_SHIFT);
	if (fsPioSeek(drive->file, pos, SEEK_TOP) != pos) {
		return (FSERR_NOT_READY);
	}
	if (isWrite) {
		size = fsPioWrite(drive->file, FS_SECTOR, buf);
	}
	else {
		size = fsPioRead(drive->file, FS_SECTOR, buf);
	}
	if (size < 0) {
		return (FSERR_NOT_READY);
	}
	return ((size == FS_SECTOR) ? 0 : FSERR_NO_SECTOR);
}
//--------------------------------------------------------------------------------------------------
// AskTrap
// Desc		: エラー処理関数に、どうするかを聞く
// Param	: デバイス
//			: 何をしていたか（FSIO_READ など）
//			: エラー
// Return	: FSTRAP_IGNORE、FSTRAP_RETRY、ほかの負の数
//--------------------------------------------------------------------------------------------------
static int AskTrap(FSDRIVE *drive, int function, int error)
{
	FSWORK *work;

	work = fsWork();
	if (work->errorTrap == 0) {
		return (error);
	}
	return ((*work->errorTrap)(function, &drive->param, error));
}
//--------------------------------------------------------------------------------------------------
// fsRead
// Desc		: 1セクター読む
// Param	: デバイス
//			: セクター
//			: 格納先
//			: 何をしているか（エラー処理関数に渡す）
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsRead(FSDRIVE *drive, unsigned long sector, unsigned char *buf, int function)
{
	int result;
	int answer;

	for (;;) {
		result = Transfer(drive, sector, buf, 0);
		if (result == 0) {
			return (0);
		}
		answer = AskTrap(drive, function, result);
		if (answer == FSTRAP_IGNORE) {
			return (0);
		}
		if (answer != FSTRAP_RETRY) {
			return (result);
		}
	}
}
//--------------------------------------------------------------------------------------------------
// fsWrite
// Desc		: 1セクター書く。cache に同じセクターがあれば、捨てる
// Param	: デバイス
//			: セクター
//			: データ
//			: 何をしているか（エラー処理関数に渡す）
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsWrite(FSDRIVE *drive, unsigned long sector, const unsigned char *buf, int function)
{
	int result;
	int answer;

	if ((drive->cacheSector == sector) && (buf != drive->cache)) {
		drive->cacheSector = FSCACHE_NONE;
	}
	for (;;) {
		result = Transfer(drive, sector, (unsigned char *)buf, 1);
		if (result == 0) {
			return (0);
		}
		answer = AskTrap(drive, function, result);
		if (answer == FSTRAP_IGNORE) {
			return (0);
		}
		if (answer != FSTRAP_RETRY) {
			return (result);
		}
	}
}
//--------------------------------------------------------------------------------------------------
// fsLoad
// Desc		: 1セクターを cache に読む。もう入っていれば、何もしない
// Param	: デバイス
//			: セクター
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsLoad(FSDRIVE *drive, unsigned long sector)
{
	int result;

	if (drive->cacheSector == sector) {
		return (0);
	}
	drive->cacheSector = FSCACHE_NONE;
	result = fsRead(drive, sector, drive->cache, FSIO_READ);
	if (result == 0) {
		drive->cacheSector = sector;
	}
	return (result);
}
//--------------------------------------------------------------------------------------------------
// fsStore
// Desc		: cache を書き戻す。書き換えたら、すぐに呼ぶ（ためておかない）
// Param	: デバイス
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsStore(FSDRIVE *drive)
{
	int result;

	result = fsWrite(drive, drive->cacheSector, drive->cache, FSIO_WRITE);
	if (result != 0) {
		drive->cacheSector = FSCACHE_NONE;
	}
	return (result);
}

//--------------------------------------------------------------------------------------------------
// ParseBoot
// Desc		: 先頭のセクターから、媒体の形を読む
// Param	: 先頭のセクター
//			: 格納先
// Return	: 0。初期化されていなければ、FSERR_NOT_FORMAT
//--------------------------------------------------------------------------------------------------
static int ParseBoot(const unsigned char *boot, FSBPB *bpb)
{
	unsigned long sectors;
	unsigned long top;
	int cluster;
	int fatLength;

	cluster = boot[BOOT_CLUSTER];
	fatLength = fsGet16(boot + BOOT_FAT_LENGTH);
	bpb->sectorSize = (unsigned short)fsGet16(boot + BOOT_SECTOR_SIZE);
	bpb->cluster = (unsigned char)cluster;
	bpb->fatCount = boot[BOOT_FAT_COUNT];
	bpb->reserved = (unsigned short)fsGet16(boot + BOOT_RESERVED);
	bpb->dirEntries = (unsigned short)fsGet16(boot + BOOT_DIR_ENTRIES);
	bpb->sectors = (unsigned short)fsGet16(boot + BOOT_SECTORS);
	bpb->media = boot[BOOT_MEDIA];
	bpb->fatLength = (unsigned char)fatLength;
	bpb->sectorsLong = fsGet32(boot + BOOT_SECTORS_LONG);
	bpb->trackSectors = (unsigned short)fsGet16(boot + BOOT_TRACK_SECTORS);
	bpb->heads = (unsigned short)fsGet16(boot + BOOT_HEADS);
	bpb->hidden = fsGet32(boot + BOOT_HIDDEN);

	if ((bpb->sectorSize != FS_SECTOR) || (cluster == 0) || ((cluster & (cluster - 1)) != 0)) {
		return (FSERR_NOT_FORMAT);
	}
	if ((bpb->reserved == 0) || (bpb->fatCount == 0) || (fatLength == 0) || (fatLength > 255) || (bpb->dirEntries == 0)) {
		return (FSERR_NOT_FORMAT);
	}
	sectors = (bpb->sectors != 0) ? (unsigned long)bpb->sectors : bpb->sectorsLong;
	top = (unsigned long)bpb->reserved + (unsigned long)bpb->fatCount * fatLength
		+ (bpb->dirEntries + FS_ENTRY_PER_SEC - 1) / FS_ENTRY_PER_SEC;
	return ((sectors > top + cluster) ? 0 : FSERR_NOT_FORMAT);
}
//--------------------------------------------------------------------------------------------------
// ApplyParam
// Desc		: 媒体の形から、FAT やディレクトリの位置を決める
// Param	: デバイス
//			: 媒体の形
// Return	: 0
//--------------------------------------------------------------------------------------------------
static int ApplyParam(FSDRIVE *drive, const FSBPB *bpb)
{
	FSPARAM *param;
	unsigned long sectors;
	unsigned long clusters;
	unsigned long limit;

	param = &drive->param;
	param->sectorSize = FS_SECTOR;
	param->sectorShift = FS_SECTOR_SHIFT;
	param->cluster = bpb->cluster;
	param->clusterShift = 0;
	while ((1 << param->clusterShift) < bpb->cluster) {
		param->clusterShift++;
	}
	param->media = bpb->media;
	param->fatTop = bpb->reserved;
	param->fatCount = bpb->fatCount;
	param->fatLength = bpb->fatLength;
	param->dirTop = param->fatTop + (unsigned long)bpb->fatCount * bpb->fatLength;
	param->dirPerSector = FS_ENTRY_PER_SEC;
	param->dirLength = (unsigned short)((bpb->dirEntries + FS_ENTRY_PER_SEC - 1) / FS_ENTRY_PER_SEC);
	param->dataTop = param->dirTop + param->dirLength;

	sectors = (bpb->sectors != 0) ? (unsigned long)bpb->sectors : bpb->sectorsLong;
	clusters = (sectors - param->dataTop) >> param->clusterShift;
	drive->fat16 = (clusters > FAT12_CLUSTER_MAX);

	// FAT に入り切らない分は、使わない
	limit = (unsigned long)bpb->fatLength * FS_SECTOR;
	limit = drive->fat16 ? (limit / 2) : (limit * 2 / 3);
	if (clusters + 2 > limit) {
		clusters = limit - 2;
	}
	param->fatMax = (unsigned short)(clusters + 2);
	param->freeCount = -1;
	param->lastCluster = 1;
	drive->ready = 1;
	return (0);
}

//--------------------------------------------------------------------------------------------------
// fsDriveInit
// Desc		: デバイスの情報を、最初の状態にする。媒体には触らない
// Param	: デバイス
//			: PIO のファイル番号
// Return	: なし
//--------------------------------------------------------------------------------------------------
void fsDriveInit(FSDRIVE *drive, int file)
{
	fsClear((unsigned char *)drive, (int)sizeof(FSDRIVE));
	drive->file = file;
	drive->param.id = -1;
	drive->param.byteShift = FS_SECTOR_SHIFT;
	drive->param.freeCount = -1;
	drive->cacheSector = FSCACHE_NONE;
}
//--------------------------------------------------------------------------------------------------
// fsDriveCheck
// Desc		: 先頭のセクターを読んで、使えるかを調べる。ファイルが差し替わっていてもよいように、使い始めるたびに呼ぶ
// Param	: デバイス
//			: 何をしているか（エラー処理関数に渡す）
// Return	: 0。使えなければ、エラー
//--------------------------------------------------------------------------------------------------
int fsDriveCheck(FSDRIVE *drive, int function)
{
	FSBPB bpb;
	int result;
	int answer;

	for (;;) {
		drive->ready = 0;
		drive->cacheSector = FSCACHE_NONE;
		result = Transfer(drive, 0, drive->cache, 0);
		if (result == 0) {
			result = ParseBoot(drive->cache, &bpb);
		}
		if (result == 0) {
			return (ApplyParam(drive, &bpb));
		}

		// 使えないものは、無視してもらっても、先に進めない
		answer = AskTrap(drive, function, result);
		if (answer != FSTRAP_RETRY) {
			return (result);
		}
	}
}
//--------------------------------------------------------------------------------------------------
// fsDriveParam
// Desc		: 媒体の形を読む。初期化されていなければ、大きさから決めた、仮のものを入れる
// Param	: デバイス
//			: 格納先
// Return	: 0。初期化されていなければ、FSERR_NOT_FORMAT。ほかのエラーでは、格納先は変わらない
//--------------------------------------------------------------------------------------------------
int fsDriveParam(FSDRIVE *drive, FSBPB *bpb)
{
	long size;
	int result;
	int i;

	drive->cacheSector = FSCACHE_NONE;
	size = fsPioSeek(drive->file, 0, SEEK_LAST);
	if (size < (long)(sShape[0].sectors << FS_SECTOR_SHIFT)) {
		return (FSERR_NOT_READY);
	}
	result = fsRead(drive, 0, drive->cache, FSIO_CTRL);
	if (result != 0) {
		return (result);
	}
	if (ParseBoot(drive->cache, bpb) == 0) {
		return (0);
	}

	// 大きさに収まる、一番大きいもの
	i = SHAPE_COUNT - 1;
	while ((i > 0) && ((long)(sShape[i].sectors << FS_SECTOR_SHIFT) > size)) {
		i--;
	}
	fsClear((unsigned char *)bpb, (int)sizeof(FSBPB));
	bpb->sectorSize = FS_SECTOR;
	bpb->cluster = sShape[i].cluster;
	bpb->fatCount = 1;
	bpb->reserved = 1;
	bpb->dirEntries = sShape[i].dirEntries;
	if (sShape[i].sectors < 0x10000) {
		bpb->sectors = (unsigned short)sShape[i].sectors;
	}
	else {
		bpb->sectorsLong = sShape[i].sectors;
	}
	bpb->media = 0xF9;
	bpb->fatLength = sShape[i].fatLength;
	bpb->trackSectors = 1;
	bpb->heads = 1;
	return (FSERR_NOT_FORMAT);
}
//--------------------------------------------------------------------------------------------------
// fsDriveSetup
// Desc		: 先頭のセクターを書く（物理フォーマット）
// Param	: デバイス
//			: 媒体の形
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsDriveSetup(FSDRIVE *drive, const FSBPB *bpb)
{
	unsigned char *boot;
	FSBPB check;
	int result;
	int i;

	boot = drive->cache;
	drive->cacheSector = FSCACHE_NONE;
	fsClear(boot, FS_SECTOR);
	for (i = 0; i < BOOT_ID; i++) {
		boot[i] = sBootMark[i];
	}
	for (i = 0; i < BOOT_ID_SIZE; i++) {
		boot[BOOT_ID + i] = sBootId[drive->file][i];
	}
	fsPut16(boot + BOOT_SECTOR_SIZE, bpb->sectorSize);
	boot[BOOT_CLUSTER] = bpb->cluster;
	fsPut16(boot + BOOT_RESERVED, bpb->reserved);
	boot[BOOT_FAT_COUNT] = bpb->fatCount;
	fsPut16(boot + BOOT_DIR_ENTRIES, bpb->dirEntries);
	fsPut16(boot + BOOT_SECTORS, bpb->sectors);
	boot[BOOT_MEDIA] = bpb->media;
	fsPut16(boot + BOOT_FAT_LENGTH, bpb->fatLength);
	fsPut16(boot + BOOT_TRACK_SECTORS, bpb->trackSectors);
	fsPut16(boot + BOOT_HEADS, bpb->heads);
	fsPut32(boot + BOOT_HIDDEN, bpb->hidden);
	fsPut32(boot + BOOT_SECTORS_LONG, bpb->sectorsLong);

	// おかしな形は、書かない
	if (ParseBoot(boot, &check) != 0) {
		return (FSERR_PARAM);
	}
	result = fsWrite(drive, 0, boot, FSIO_CTRL);
	if (result != 0) {
		return (result);
	}
	return (ApplyParam(drive, bpb));
}
