//--------------------------------------------------------------------------------------------------
// File		: fsys.h
// Desc		: バックアップメモリのファイルシステム（FILELIB の fsys_* の中身）。ROM の中だけで使う
//
// 出典: 関数の意味、メモリの配置は FILELIB.TXT。構造体の並びとエラーの番号は、アプリと受け渡しするので FSYS.H に合わせた。
//       FILELIB.TXT に書かれていない所は、本物の PC-FXGA で試した結果に合わせた（「実機」と書いた所）
// 媒体は、ホストのファイル。PIO のファイル番号 0 が内蔵（/SRAM）、1 がカード（/CARD）。開く命令は要らない
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_FSYS_H__
#define	__ROM_FSYS_H__

#define	FS_SECTOR			(128)		// 1セクターのバイト数。この大きさだけを扱う
#define	FS_SECTOR_SHIFT		(7)
#define	FS_ENTRY			(32)		// ディレクトリの1項目のバイト数
#define	FS_ENTRY_PER_SEC	(4)
#define	FS_PATH				(128)		// パスの最大。終わりの 0 を含む
#define	FS_NAME_MAIN		(18)		// 主ファイル名
#define	FS_NAME_EXT			(3)			// 拡張子
#define	FS_KEY				(FS_NAME_MAIN + FS_NAME_EXT)	// 比べるための名前。余りは空白
#define	FS_NAME_STR			(FS_KEY + 2)	// 名前の文字列。'.' と、終わりの 0 を含む
#define	FS_FILE_COUNT		(16)		// 同時に開けるファイルの数
#define	FS_DRIVE_COUNT		(2)

// エラー
#define	FSERR_PARAM			(-1)
#define	FSERR_PATH_LONG		(-11)
#define	FSERR_NAME_LONG		(-12)
#define	FSERR_EXT_LONG		(-13)
#define	FSERR_DEVICE		(-14)
#define	FSERR_NO_FILE		(-15)
#define	FSERR_PATH			(-16)
#define	FSERR_NAME			(-17)
#define	FSERR_MOUNTED		(-18)
#define	FSERR_UNMOUNTED		(-19)
#define	FSERR_MOUNT_BUSY	(-20)
#define	FSERR_NO_HANDLE		(-22)
#define	FSERR_HANDLE		(-23)
#define	FSERR_MODE			(-24)
#define	FSERR_SEEK			(-25)
#define	FSERR_CUR_DIR		(-27)
#define	FSERR_COMMAND		(-28)
#define	FSERR_NOT_FORMAT	(-29)
#define	FSERR_NO_MEMORY		(-30)
#define	FSERR_BUSY			(-31)
#define	FSERR_EXIST			(-32)
#define	FSERR_FAT			(-33)
#define	FSERR_DIR_FULL		(-34)
#define	FSERR_DISK_FULL		(-35)
#define	FSERR_NOT_READY		(-39)
#define	FSERR_NO_SECTOR		(-40)

// エラー処理関数に渡す、何をしていたか
#define	FSIO_READ			(0)
#define	FSIO_WRITE			(1)
#define	FSIO_CHECK			(2)
#define	FSIO_CTRL			(3)
#define	FSIO_WCHECK			(4)

// エラー処理関数の答え。ほかの負の数なら、エラーにする
#define	FSTRAP_IGNORE		(0)
#define	FSTRAP_RETRY		(-1)

// ディレクトリの項目の中の位置（名前は fsdir.c）
#define	FSENT_ATTR			(11)
#define	FSENT_TIME			(22)
#define	FSENT_CLUSTER		(26)
#define	FSENT_SIZE			(28)

// ファイルの属性
#define	FSATTR_SYSTEM		(0x04)
#define	FSATTR_VOLUME		(0x08)
#define	FSATTR_DIR			(0x10)
#define	FSATTR_ARCHIVE		(0x20)

// デバイスドライバの情報。mount、getfsys で受け渡しする
typedef struct tagFSDRIVER {
	unsigned char	name[16];
	int				(*call)();
	void			*device;		// 標準の2つでは、FSDRIVE（先頭が FSPARAM）
	long			busy;			// 使っている数（開いたファイル、検索、カレントディレクトリ）
	struct tagFSDRIVER	*back;
	struct tagFSDRIVER	*next;
	int				pathLength;
	unsigned char	path[FS_PATH];	// 先頭の '/' は付けない（実機）。pathLength も同じ
} FSDRIVER;

// 検索の情報
typedef struct {
	int				active;			// 0 以外なら、検索中（FSFIND_*）
	FSDRIVER		*driver;		// 一番上の検索では 0
	unsigned char	work[64];		// FSSEARCH
	long			size;
	long			time;
	int				attr;
	unsigned char	path[FS_PATH];	// ディレクトリ（先頭の '/' は付けない。実機）、0、ファイル名、0
	unsigned char	*name;
	unsigned char	*userPath;
	int				nameMax;
} FSFIND;
#define	FSFIND_ROOT			(1)			// 一番上（SRAM と CARD が並んでいる所）
#define	FSFIND_DIR			(2)

// デバイスの情報。エラー処理関数に渡す
typedef struct {
	int				id;				// -1（実機）
	long			recordOffset;
	int				recordShift;
	int				byteShift;
	int				(*call)();
	unsigned short	eject;
	unsigned short	sectorSize;
	unsigned char	sectorShift;
	unsigned char	cluster;		// 1クラスターのセクター数
	unsigned char	clusterShift;
	unsigned char	media;
	unsigned long	fatTop;
	unsigned char	fatCount;
	unsigned char	fatLength;		// FAT 1つのセクター数
	unsigned short	fatMax;			// FAT の項目の数。クラスター番号の最大 + 1
	unsigned long	dirTop;
	unsigned short	dirPerSector;
	unsigned short	dirLength;		// ルートディレクトリのセクター数
	unsigned long	dataTop;
	long			freeCount;		// 空きクラスターの数。-1 なら、数えていない
	unsigned short	lastCluster;	// 最後に割り当てたクラスター
	unsigned short	curCluster;		// カレントディレクトリ（ルートは 0）
	unsigned char	curName[64];
} FSPARAM;

// 媒体の形（BIOS パラメータ）
typedef struct {
	unsigned short	sectorSize;
	unsigned char	cluster;
	unsigned char	fatCount;
	unsigned short	reserved;
	unsigned short	dirEntries;
	unsigned short	sectors;		// 全セクター数。0 なら sectorsLong を使う
	unsigned char	media;
	unsigned char	fatLength;
	unsigned long	sectorsLong;
	unsigned short	trackSectors;
	unsigned short	heads;
	unsigned long	hidden;
} FSBPB;

// 標準のデバイス
typedef struct {
	FSPARAM			param;			// 先頭に置く（エラー処理関数には、これを渡す）
	int				file;			// PIO のファイル番号
	int				ready;			// 0 以外なら、param が使える（初期化済み）
	int				fat16;
	unsigned long	cacheSector;	// cache の中身。FSCACHE_NONE なら、なし
	unsigned char	cache[FS_SECTOR];
} FSDRIVE;

// ディレクトリの項目の場所
typedef struct {
	unsigned long	sector;
	int				offset;
} FSPLACE;

// 開いているファイル
typedef struct {
	FSDRIVER		*driver;		// 0 なら、空き
	int				mode;
	FSPLACE			place;
	int				first;			// 先頭のクラスター。0 なら、まだない
	int				index;			// cluster が、先頭から何番目か
	int				cluster;		// 最後に使ったクラスター。0 なら、なし
	unsigned long	size;
	unsigned long	pos;
	unsigned long	time;
	int				isChanged;		// 閉じるときに、ディレクトリの項目を書く
	int				isTimeSet;		// 日時は time を使う
} FSFILE;

// 全体の状態。FILELIB.A の中の、84バイトの領域に置く（fsWork）
typedef struct {
	unsigned long	magic;			// FSWORK_MAGIC なら、fsys_init が済んでいる
	unsigned char	*heapTop;
	unsigned char	*heapEnd;
	int				(*errorTrap)();
	unsigned long	time;			// 内部日付
	FSDRIVER		*drivers;		// 登録したドライバのリスト
	FSDRIVER		*standard;		// 標準の2つ（配列）
	FSDRIVE			*drives;
	FSFILE			*files;
	FSDRIVER		*curDriver;		// カレントディレクトリのあるドライバ。0 なら、なし
	unsigned char	*curPath;		// カレントディレクトリ。空なら、なし
} FSWORK;

#define	FSWORK_MAGIC		(0x53465A48)
#define	FSCACHE_NONE		(0xFFFFFFFF)

// fsglue.s
FSWORK *fsWork(void);
long fsPioRead(int fh, long size, unsigned char *buf);
long fsPioWrite(int fh, long size, unsigned char *buf);
long fsPioSeek(int fh, long pos, int from);

// fsys.c。FILELIB の関数。番号は startup.s の表
int fsys_init(unsigned char *top, unsigned char *end, int (*trap)());
int fsys_mount(unsigned char *path, FSDRIVER *driver);
int fsys_ctrl(unsigned char *path, int no, unsigned char *buf, int size);
FSDRIVER *fsys_getfsys(unsigned char *path);
int fsys_format(unsigned char *path, unsigned char *id);
long fsys_diskfree(unsigned char *path);
long fsys_getblocks(unsigned char *path);
int fsys_open(unsigned char *path, int mode);
int fsys_read(int handle, unsigned char *buf, int size);
int fsys_write(int handle, unsigned char *buf, int size);
long fsys_seek(int handle, long offset, int base);
long fsys_htime(int handle, long time);
int fsys_close(int handle);
int fsys_delete(unsigned char *path);
int fsys_rename(unsigned char *path, unsigned char *name);
int fsys_mkdir(unsigned char *path);
int fsys_rmdir(unsigned char *path);
int fsys_chdir(unsigned char *path);
int fsys_curdir(unsigned char *buf);
int fsys_ffiles(FSFIND *find, unsigned char *path);
int fsys_nfiles(FSFIND *find);
int fsys_efiles(FSFIND *find);
unsigned long fsys_datetime(unsigned long time);

// fsheap.c
int fsys_m_init(unsigned char *top, unsigned char *end);
void *fsys_malloc(int size);
int fsys_free(void *address);
int fsys_setblock(char *address, int size);

// fsdrive.c
void fsDriveInit(FSDRIVE *drive, int file);
int fsDriveCheck(FSDRIVE *drive, int function);
int fsDriveParam(FSDRIVE *drive, FSBPB *bpb);
int fsDriveSetup(FSDRIVE *drive, const FSBPB *bpb);
int fsRead(FSDRIVE *drive, unsigned long sector, unsigned char *buf, int function);
int fsWrite(FSDRIVE *drive, unsigned long sector, const unsigned char *buf, int function);
int fsLoad(FSDRIVE *drive, unsigned long sector);
int fsStore(FSDRIVE *drive);
void fsClear(unsigned char *p, int size);
int fsGet16(const unsigned char *p);
unsigned long fsGet32(const unsigned char *p);
void fsPut16(unsigned char *p, int value);
void fsPut32(unsigned char *p, unsigned long value);

// fsfat.c
int fsFatNext(FSDRIVE *drive, int cluster);
int fsFatAlloc(FSDRIVE *drive, int previous);
int fsFatFree(FSDRIVE *drive, int cluster);
int fsFatCut(FSDRIVE *drive, int cluster);
int fsFatFormat(FSDRIVE *drive);
long fsFatCount(FSDRIVE *drive);
unsigned long fsClusterSector(FSDRIVE *drive, int cluster);

// fsdir.c
int fsMakeKey(const unsigned char *name, unsigned char *key);
void fsEntryKey(const unsigned char *entry, unsigned char *key);
void fsEntryName(const unsigned char *entry, unsigned char *name);
void fsEntrySetKey(unsigned char *entry, const unsigned char *key);
int fsDirRead(FSDRIVE *drive, int dir, int index, unsigned char *entry, FSPLACE *place);
int fsDirFind(FSDRIVE *drive, int dir, const unsigned char *key, unsigned char *entry, FSPLACE *place);
int fsDirAdd(FSDRIVE *drive, int dir, const unsigned char *entry, FSPLACE *place);
int fsDirWrite(FSDRIVE *drive, const FSPLACE *place, const unsigned char *entry);
int fsMatch(const unsigned char *pattern, const unsigned char *name);

#endif	// __ROM_FSYS_H__
