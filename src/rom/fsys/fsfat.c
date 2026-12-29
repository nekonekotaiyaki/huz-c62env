//--------------------------------------------------------------------------------------------------
// File		: fsfat.c
// Desc		: FAT（どのクラスターが、どの順でつながっているかの表）
//
// 1クラスターは、12ビットか16ビット（FSDRIVE の fat16）。0 が空き、最大の値に近いものが、終わり
//--------------------------------------------------------------------------------------------------
#include "fsys.h"

#define	CLUSTER_FIRST		(2)
#define	FAT_FREE			(0)
#define	FAT_LAST			(0xFFFF)	// 終わり。12ビットなら、下位12ビットを使う
#define	FAT12_LAST_MIN		(0xFF8)
#define	FAT16_LAST_MIN		(0xFFF8)

static int GetFat(FSDRIVE *drive, int cluster);
static int PutFat(FSDRIVE *drive, int cluster, int value);
static int IsCluster(FSDRIVE *drive, int cluster);

//--------------------------------------------------------------------------------------------------
// IsCluster
// Desc		: データのクラスターの番号か
// Param	: デバイス
//			: 番号
// Return	: 0 以外なら、そう
//--------------------------------------------------------------------------------------------------
static int IsCluster(FSDRIVE *drive, int cluster)
{
	return ((cluster >= CLUSTER_FIRST) && (cluster < (int)drive->param.fatMax));
}
//--------------------------------------------------------------------------------------------------
// GetFat
// Desc		: FAT の1項目を読む
// Param	: デバイス
//			: クラスター
// Return	: 値（0〜0xFFFF）。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int GetFat(FSDRIVE *drive, int cluster)
{
	unsigned long pos;
	int value;
	int result;
	int i;

	pos = drive->fat16 ? (cluster * 2) : (cluster + (cluster >> 1));
	value = 0;

	// 12ビットでは、2バイトが、セクターをまたぐことがある
	for (i = 0; i < 2; i++) {
		result = fsLoad(drive, drive->param.fatTop + (pos >> FS_SECTOR_SHIFT));
		if (result != 0) {
			return (result);
		}
		value |= (int)drive->cache[pos & (FS_SECTOR - 1)] << (i * 8);
		pos++;
	}
	if (!drive->fat16) {
		value = ((cluster & 1) != 0) ? (value >> 4) : (value & 0xFFF);
	}
	return (value);
}
//--------------------------------------------------------------------------------------------------
// PutFat
// Desc		: FAT の1項目を書く。FAT が2つ以上あれば、全部に書く
// Param	: デバイス
//			: クラスター
//			: 値
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int PutFat(FSDRIVE *drive, int cluster, int value)
{
	unsigned long top;
	unsigned long pos;
	unsigned char *p;
	int mask;
	int result;
	int copy;
	int i;

	mask = 0xFFFF;
	if (!drive->fat16) {
		mask = 0x0FFF;
		if ((cluster & 1) != 0) {
			mask = 0xFFF0;
			value <<= 4;
		}
	}
	for (copy = 0; copy < (int)drive->param.fatCount; copy++) {
		top = drive->param.fatTop + (unsigned long)copy * drive->param.fatLength;
		pos = drive->fat16 ? (cluster * 2) : (cluster + (cluster >> 1));
		for (i = 0; i < 2; i++) {
			result = fsLoad(drive, top + (pos >> FS_SECTOR_SHIFT));
			if (result != 0) {
				return (result);
			}
			p = &drive->cache[pos & (FS_SECTOR - 1)];
			*p = (unsigned char)((*p & ~(mask >> (i * 8))) | ((value & mask) >> (i * 8)));

			// 2バイトが同じセクターなら、書くのは1回
			if ((i == 1) || ((pos & (FS_SECTOR - 1)) == FS_SECTOR - 1)) {
				result = fsStore(drive);
				if (result != 0) {
					return (result);
				}
			}
			pos++;
		}
	}
	return (0);
}

//--------------------------------------------------------------------------------------------------
// fsClusterSector
// Desc		: クラスターの先頭のセクター
// Param	: デバイス
//			: クラスター
// Return	: セクター
//--------------------------------------------------------------------------------------------------
unsigned long fsClusterSector(FSDRIVE *drive, int cluster)
{
	return (drive->param.dataTop + ((unsigned long)(cluster - CLUSTER_FIRST) << drive->param.clusterShift));
}
//--------------------------------------------------------------------------------------------------
// fsFatNext
// Desc		: 次のクラスター
// Param	: デバイス
//			: クラスター
// Return	: 次のクラスター。終わりなら 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsFatNext(FSDRIVE *drive, int cluster)
{
	int next;

	if (!IsCluster(drive, cluster)) {
		return (FSERR_FAT);
	}
	next = GetFat(drive, cluster);
	if (next < 0) {
		return (next);
	}
	if (next >= (drive->fat16 ? FAT16_LAST_MIN : FAT12_LAST_MIN)) {
		return (0);
	}
	return (IsCluster(drive, next) ? next : FSERR_FAT);
}
//--------------------------------------------------------------------------------------------------
// fsFatAlloc
// Desc		: 空きのクラスターを1つ使う
// Param	: デバイス
//			: つなげる前のクラスター。なければ 0
// Return	: クラスター。空きがなければ FSERR_DISK_FULL。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsFatAlloc(FSDRIVE *drive, int previous)
{
	int cluster;
	int value;
	int result;
	int count;

	cluster = drive->param.lastCluster;
	for (count = drive->param.fatMax - CLUSTER_FIRST; count > 0; count--) {
		cluster++;
		if (!IsCluster(drive, cluster)) {
			cluster = CLUSTER_FIRST;
		}
		value = GetFat(drive, cluster);
		if (value < 0) {
			return (value);
		}
		if (value == FAT_FREE) {
			break;
		}
	}
	if (count <= 0) {
		return (FSERR_DISK_FULL);
	}

	// 先に終わりの印を付けてから、つなぐ。途中で止まっても、前のファイルは壊れない
	result = PutFat(drive, cluster, FAT_LAST);
	if ((result == 0) && (previous != 0)) {
		result = PutFat(drive, previous, cluster);
	}
	if (result != 0) {
		return (result);
	}
	drive->param.lastCluster = (unsigned short)cluster;
	if (drive->param.freeCount > 0) {
		drive->param.freeCount--;
	}
	return (cluster);
}
//--------------------------------------------------------------------------------------------------
// fsFatFree
// Desc		: つながっているクラスターを、全部、空きにする
// Param	: デバイス
//			: 先頭のクラスター。0 なら、何もしない
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsFatFree(FSDRIVE *drive, int cluster)
{
	int next;
	int result;

	while (cluster != 0) {
		next = fsFatNext(drive, cluster);
		if (next < 0) {
			return (next);
		}
		result = PutFat(drive, cluster, FAT_FREE);
		if (result != 0) {
			return (result);
		}
		if (drive->param.freeCount >= 0) {
			drive->param.freeCount++;
		}
		cluster = next;
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsFatCut
// Desc		: クラスターを終わりにして、その後ろを空きにする
// Param	: デバイス
//			: 終わりにするクラスター
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsFatCut(FSDRIVE *drive, int cluster)
{
	int next;
	int result;

	next = fsFatNext(drive, cluster);
	if (next <= 0) {
		return (next);
	}
	result = PutFat(drive, cluster, FAT_LAST);
	if (result != 0) {
		return (result);
	}
	return (fsFatFree(drive, next));
}
//--------------------------------------------------------------------------------------------------
// fsFatFormat
// Desc		: FAT とルートディレクトリを、空にする
// Param	: デバイス
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsFatFormat(FSDRIVE *drive)
{
	unsigned long sector;
	unsigned long offset;
	int result;

	for (sector = drive->param.fatTop; sector < drive->param.dataTop; sector++) {
		offset = sector - drive->param.fatTop;
		drive->cacheSector = sector;
		fsClear(drive->cache, FS_SECTOR);

		// FAT の先頭の2項目は、メディアの番号と、終わりの印
		if ((sector < drive->param.dirTop) && ((offset % drive->param.fatLength) == 0)) {
			drive->cache[0] = drive->param.media;
			drive->cache[1] = 0xFF;
			drive->cache[2] = 0xFF;
			if (drive->fat16) {
				drive->cache[3] = 0xFF;
			}
		}
		result = fsStore(drive);
		if (result != 0) {
			return (result);
		}
	}
	drive->param.freeCount = drive->param.fatMax - CLUSTER_FIRST;
	drive->param.lastCluster = CLUSTER_FIRST - 1;
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsFatCount
// Desc		: 空きのクラスターの数
// Param	: デバイス
// Return	: 数。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
long fsFatCount(FSDRIVE *drive)
{
	long count;
	int cluster;
	int value;

	if (drive->param.freeCount >= 0) {
		return (drive->param.freeCount);
	}
	count = 0;
	for (cluster = CLUSTER_FIRST; cluster < (int)drive->param.fatMax; cluster++) {
		value = GetFat(drive, cluster);
		if (value < 0) {
			return (value);
		}
		if (value == FAT_FREE) {
			count++;
		}
	}
	drive->param.freeCount = count;
	return (count);
}
