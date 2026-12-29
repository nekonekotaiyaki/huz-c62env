//--------------------------------------------------------------------------------------------------
// File		: fsys.c
// Desc		: バックアップメモリのファイルシステム。FILELIB の fsys_* の入口（入口表 0xFFF00008 から、番号で来る）
//
// アプリのスタックで動く。状態は、FILELIB.A の中の領域（FSWORK）と、fsys_init でもらったヒープに置く
//
// 【実機で確かめて、合わせた所】
//   - fsys_init の直後は、カレントディレクトリがない。fsys_curdir は "/"、相対パスは FSERR_UNMOUNTED
//   - 途中のディレクトリがないときも、FSERR_NO_FILE
//   - 1つのファイルを、何度でも開ける。開いているファイルを消せる。読み込みも書き込みも指定しなくても、開ける
//   - 書き込み用のハンドルで読む、読み込み用のハンドルで書くのは、FSERR_MODE
//   - 一番上には、マウントした名前が並んでいる。fsys_ffiles の "/SRAM" は、中身ではなく、"SRAM" という項目を返す
// 【実機と違う所】
//   - 中にファイルのあるディレクトリを、実機の fsys_rmdir は消してしまい、ファイルの領域が空きに戻らなくなる。
//     FILELIB.TXT ではエラーになる約束なので、エラーにした
// 【CAUTION】分からないので、次のように決めた
//   - fsys_mount で足したドライバは、登録と、fsys_getfsys で探すところまで。呼び出し方が分からないので、
//     その下のファイルを使うと FSERR_DEVICE
//   - FSDRIVER と FSPARAM の call は、0 にしておく（実機では、ROM の中の番地が入っている）
//   - 2つ以上のハンドルで、同じファイルに書くと、最後に閉じたものの大きさになる
//   - 開いているファイルの、名前の変更は、エラー
//   - 使用中のデバイスには、IPL レコードと BIOS パラメータを書けない
//   - 見つからなかった fsys_ffiles は、使用中にしない（fsys_efiles を呼ばなくてもよい）
//--------------------------------------------------------------------------------------------------
#include "fsys.h"

#define	OPEN_READ			(0x0001)
#define	OPEN_WRITE			(0x0002)
#define	OPEN_APPEND			(0x0008)
#define	OPEN_CREATE			(0x0200)
#define	OPEN_TRUNCATE		(0x0400)
#define	OPEN_EXCLUSIVE		(0x0800)

#define	SEEK_TOP			(0)
#define	SEEK_CURRENT		(1)
#define	SEEK_LAST			(2)

#define	CTRL_IPL_READ		(5)
#define	CTRL_IPL_WRITE		(6)
#define	CTRL_BPB_GET		(7)
#define	CTRL_BPB_SET		(8)
#define	CTRL_STATUS			(9)

#define	STATUS_FORMATTED	(0x02)
#define	STATUS_READY		(0x04)

#define	TIME_READ			(0xFFFFFFFF)

// パスで指した所
typedef struct {
	FSDRIVER		*driver;
	FSDRIVE			*drive;
	int				isRoot;			// 0 以外なら、デバイスのルート。下の4つは使えない
	int				isMissing;		// 0 以外なら、途中のディレクトリがない
	int				dir;			// 親のディレクトリの、先頭のクラスター。ルートは 0
	unsigned char	key[FS_KEY];
	unsigned char	entry[FS_ENTRY];
	FSPLACE			place;
	unsigned char	path[FS_PATH];	// 絶対パス
} FSTARGET;

// 検索の途中（FSFIND の work に置く）
typedef struct {
	int				isTop;			// 0 以外なら、一番上。dir は使わない
	int				dir;
	int				index;
	unsigned char	pattern[FS_NAME_STR];
} FSSEARCH;

static const char *const sDriverName[FS_DRIVE_COUNT] = { "/DOS/SRAM", "/DOS/CARD" };
static const char *const sDriverPath[FS_DRIVE_COUNT] = { "/SRAM", "/CARD" };
static const char sFormatId[] = "FSYS_FORMAT_OK";

static int IsReady(FSWORK *work);
static int TextSize(const unsigned char *s);
static void CopyText(unsigned char *out, const unsigned char *s);
static int IsSame(const unsigned char *a, const unsigned char *b, int size);
static int MakePath(FSWORK *work, const unsigned char *path, unsigned char *out);
static FSDRIVER *FindDriver(FSWORK *work, const unsigned char *path);
static FSDRIVE *GetDrive(FSWORK *work, FSDRIVER *driver);
static int UseDriver(FSWORK *work, const unsigned char *path, FSTARGET *target);
static int FindTarget(const unsigned char *path, FSTARGET *target, int function);
static int IsDir(const FSTARGET *target);
static int DirCluster(const FSTARGET *target);
static FSFILE *FindOpen(FSWORK *work, const FSTARGET *target);
static FSFILE *GetFile(FSWORK *work, int handle);
static int SeekCluster(FSFILE *file, int index, int isAlloc);
static int WriteEntry(FSFILE *file);
static int CutFile(FSFILE *file);
static int NextFile(FSFIND *find);
static int NextDriver(FSFIND *find);
static void NewEntry(unsigned char *entry, int attr, unsigned long time, int cluster);

//--------------------------------------------------------------------------------------------------
// IsReady
// Desc		: fsys_init が済んでいるか
// Param	: 状態
// Return	: 0 以外なら、済んでいる
//--------------------------------------------------------------------------------------------------
static int IsReady(FSWORK *work)
{
	return (work->magic == FSWORK_MAGIC);
}
//--------------------------------------------------------------------------------------------------
// TextSize
// Desc		: 文字列の長さ
// Param	: 文字列
// Return	: バイト数（終わりの 0 は含まない）
//--------------------------------------------------------------------------------------------------
static int TextSize(const unsigned char *s)
{
	int size;

	for (size = 0; s[size] != 0; size++) {
	}
	return (size);
}
//--------------------------------------------------------------------------------------------------
// CopyText
// Desc		: 文字列を写す
// Param	: 格納先
//			: 文字列
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void CopyText(unsigned char *out, const unsigned char *s)
{
	while (*s != 0) {
		*out++ = *s++;
	}
	*out = 0;
}
//--------------------------------------------------------------------------------------------------
// IsSame
// Desc		: 同じ中身か
// Param	: データ
//			: データ
//			: バイト数
// Return	: 0 以外なら、同じ
//--------------------------------------------------------------------------------------------------
static int IsSame(const unsigned char *a, const unsigned char *b, int size)
{
	while (size > 0) {
		if (*a++ != *b++) {
			return (0);
		}
		size--;
	}
	return (1);
}
//--------------------------------------------------------------------------------------------------
// MakePath
// Desc		: パスを、絶対パスにする。"." と ".."、続いた '/'、最後の '/' は、なくなる。一番上は、空の文字列
// Param	: 状態
//			: パス
//			: 格納先（FS_PATH バイト）
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int MakePath(FSWORK *work, const unsigned char *path, unsigned char *out)
{
	int size;
	int length;
	int i;

	if ((path == 0) || (*path == 0)) {
		return (FSERR_PATH);
	}
	size = 0;
	if (*path != '/') {
		if (work->curDriver == 0) {
			return (FSERR_UNMOUNTED);
		}
		CopyText(out, work->curPath);
		size = TextSize(out);
	}
	while (*path != 0) {
		if (*path == '/') {
			path++;
			continue;
		}
		for (length = 0; (path[length] != 0) && (path[length] != '/'); length++) {
		}
		if ((length == 1) && (path[0] == '.')) {
			// 今の所のまま
		}
		else if ((length == 2) && (path[0] == '.') && (path[1] == '.')) {
			while ((size > 0) && (out[--size] != '/')) {
			}
		}
		else {
			if (size + 1 + length >= FS_PATH) {
				return (FSERR_PATH_LONG);
			}
			out[size++] = '/';
			for (i = 0; i < length; i++) {
				out[size++] = path[i];
			}
		}
		path += length;
	}
	out[size] = 0;
	return (0);
}
//--------------------------------------------------------------------------------------------------
// FindDriver
// Desc		: 絶対パスを受け持つドライバを探す。いくつかあれば、パスの長いほう
// Param	: 状態
//			: 絶対パス
// Return	: ドライバ。なければ 0
//--------------------------------------------------------------------------------------------------
static FSDRIVER *FindDriver(FSWORK *work, const unsigned char *path)
{
	FSDRIVER *driver;
	FSDRIVER *best;
	int size;

	best = 0;
	if (*path == 0) {
		return (0);
	}
	path++;						// 登録したパスには、先頭の '/' がない
	size = TextSize(path);
	for (driver = work->drivers; driver != 0; driver = driver->next) {
		if ((driver->pathLength > size) || !IsSame(driver->path, path, driver->pathLength)) {
			continue;
		}
		if ((path[driver->pathLength] != 0) && (path[driver->pathLength] != '/')) {
			continue;
		}
		if ((best == 0) || (driver->pathLength > best->pathLength)) {
			best = driver;
		}
	}
	return (best);
}
//--------------------------------------------------------------------------------------------------
// GetDrive
// Desc		: ドライバのデバイス
// Param	: 状態
//			: ドライバ
// Return	: デバイス。標準の2つでなければ 0
//--------------------------------------------------------------------------------------------------
static FSDRIVE *GetDrive(FSWORK *work, FSDRIVER *driver)
{
	int i;

	for (i = 0; i < FS_DRIVE_COUNT; i++) {
		if (driver == &work->standard[i]) {
			return (&work->drives[i]);
		}
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// UseDriver
// Desc		: パスから、使うデバイスを決める。媒体には触らない
// Param	: 状態
//			: パス
//			: 結果の格納先（driver、drive、path だけ）
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int UseDriver(FSWORK *work, const unsigned char *path, FSTARGET *target)
{
	int result;

	if (!IsReady(work)) {
		return (FSERR_UNMOUNTED);
	}
	result = MakePath(work, path, target->path);
	if (result != 0) {
		return (result);
	}
	target->driver = FindDriver(work, target->path);
	if (target->driver == 0) {
		return (FSERR_UNMOUNTED);
	}
	target->drive = GetDrive(work, target->driver);
	return ((target->drive != 0) ? 0 : FSERR_DEVICE);
}
//--------------------------------------------------------------------------------------------------
// FindTarget
// Desc		: パスで指した項目を探す
// Param	: パス
//			: 結果の格納先
//			: 何をするか（エラー処理関数に渡す）
// Return	: 0。最後の名前だけがなければ FSERR_NO_FILE（isMissing が 0 なら、dir と key は使える）。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int FindTarget(const unsigned char *path, FSTARGET *target, int function)
{
	unsigned char name[FS_PATH];
	const unsigned char *p;
	int result;
	int size;

	result = UseDriver(fsWork(), path, target);
	if (result != 0) {
		return (result);
	}
	if ((target->driver->busy == 0) || !target->drive->ready) {
		result = fsDriveCheck(target->drive, function);
		if (result != 0) {
			return (result);
		}
	}
	target->dir = 0;
	target->isRoot = 1;
	target->isMissing = 0;
	p = target->path + 1 + target->driver->pathLength;
	while (*p == '/') {
		p++;
		for (size = 0; (*p != 0) && (*p != '/'); size++) {
			name[size] = *p++;
		}
		name[size] = 0;
		result = fsMakeKey(name, target->key);
		if (result != 0) {
			return (result);
		}

		// 前の名前が、今の名前の親
		if (!target->isRoot) {
			if (!IsDir(target)) {
				return (FSERR_PATH);
			}
			target->dir = DirCluster(target);
		}
		target->isRoot = 0;
		result = fsDirFind(target->drive, target->dir, target->key, target->entry, &target->place);
		if (result != 0) {
			target->isMissing = (*p != 0);
			return (result);
		}
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// IsDir
// Desc		: 指した所が、ディレクトリか
// Param	: 指した所
// Return	: 0 以外なら、ディレクトリ
//--------------------------------------------------------------------------------------------------
static int IsDir(const FSTARGET *target)
{
	return (target->isRoot || ((target->entry[FSENT_ATTR] & FSATTR_DIR) != 0));
}
//--------------------------------------------------------------------------------------------------
// DirCluster
// Desc		: 指したディレクトリの、先頭のクラスター
// Param	: 指した所
// Return	: クラスター。ルートは 0
//--------------------------------------------------------------------------------------------------
static int DirCluster(const FSTARGET *target)
{
	return (target->isRoot ? 0 : fsGet16(target->entry + FSENT_CLUSTER));
}
//--------------------------------------------------------------------------------------------------
// FindOpen
// Desc		: 指したファイルを開いているハンドルを探す
// Param	: 状態
//			: 指した所
// Return	: ファイル。なければ 0
//--------------------------------------------------------------------------------------------------
static FSFILE *FindOpen(FSWORK *work, const FSTARGET *target)
{
	FSFILE *file;
	int i;

	for (i = 0; i < FS_FILE_COUNT; i++) {
		file = &work->files[i];
		if ((file->driver == target->driver) && (file->place.sector == target->place.sector)
			&& (file->place.offset == target->place.offset)) {
			return (file);
		}
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// GetFile
// Desc		: ハンドルのファイル
// Param	: 状態
//			: ハンドル
// Return	: ファイル。開いていなければ 0
//--------------------------------------------------------------------------------------------------
static FSFILE *GetFile(FSWORK *work, int handle)
{
	if (!IsReady(work) || (handle < 0) || (handle >= FS_FILE_COUNT) || (work->files[handle].driver == 0)) {
		return (0);
	}
	return (&work->files[handle]);
}
//--------------------------------------------------------------------------------------------------
// SeekCluster
// Desc		: ファイルの、何番目かのクラスター
// Param	: ファイル
//			: 番号
//			: 0 以外なら、足りない分を割り当てる
// Return	: クラスター。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int SeekCluster(FSFILE *file, int index, int isAlloc)
{
	FSDRIVE *drive;
	int next;

	drive = (FSDRIVE *)file->driver->device;
	if (file->first == 0) {
		if (!isAlloc) {
			return (FSERR_FAT);
		}
		next = fsFatAlloc(drive, 0);
		if (next < 0) {
			return (next);
		}
		file->first = next;
		file->cluster = 0;
		file->isChanged = 1;
	}
	if ((file->cluster == 0) || (index < file->index)) {
		file->cluster = file->first;
		file->index = 0;
	}
	while (file->index < index) {
		next = fsFatNext(drive, file->cluster);
		if ((next == 0) && isAlloc) {
			next = fsFatAlloc(drive, file->cluster);
		}
		if (next <= 0) {
			return ((next == 0) ? FSERR_FAT : next);
		}
		file->cluster = next;
		file->index++;
	}
	return (file->cluster);
}
//--------------------------------------------------------------------------------------------------
// WriteEntry
// Desc		: 開いているファイルの、大きさ、日時、先頭のクラスターを、ディレクトリに書く
// Param	: ファイル
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int WriteEntry(FSFILE *file)
{
	unsigned char entry[FS_ENTRY];
	FSDRIVE *drive;
	int result;
	int i;

	drive = (FSDRIVE *)file->driver->device;
	result = fsLoad(drive, file->place.sector);
	if (result != 0) {
		return (result);
	}
	for (i = 0; i < FS_ENTRY; i++) {
		entry[i] = drive->cache[file->place.offset + i];
	}
	fsPut32(entry + FSENT_TIME, file->isTimeSet ? file->time : fsWork()->time);
	fsPut16(entry + FSENT_CLUSTER, file->first);
	fsPut32(entry + FSENT_SIZE, file->size);
	return (fsDirWrite(drive, &file->place, entry));
}
//--------------------------------------------------------------------------------------------------
// CutFile
// Desc		: ファイルを、今の位置で切り詰める
// Param	: ファイル
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int CutFile(FSFILE *file)
{
	FSDRIVE *drive;
	int cluster;
	int result;

	drive = (FSDRIVE *)file->driver->device;
	result = 0;
	if (file->pos == 0) {
		cluster = file->first;
		file->first = 0;
		file->cluster = 0;
		file->size = 0;

		// 先に、ディレクトリを空のファイルにする。空きにしたクラスターを、ディレクトリが指していることはない
		if ((cluster != 0) && (file->place.sector != 0)) {
			result = WriteEntry(file);
			if (result == 0) {
				result = fsFatFree(drive, cluster);
			}
		}
	}
	else {
		cluster = SeekCluster(file, (int)((file->pos - 1) >> (FS_SECTOR_SHIFT + drive->param.clusterShift)), 0);
		result = (cluster < 0) ? cluster : fsFatCut(drive, cluster);
	}
	if (result == 0) {
		file->size = file->pos;
		file->isChanged = 1;
		file->isTimeSet = 0;
	}
	return (result);
}
//--------------------------------------------------------------------------------------------------
// NewEntry
// Desc		: ディレクトリの項目を作る。名前は、空のまま
// Param	: 格納先
//			: 属性
//			: 日時
//			: 先頭のクラスター
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void NewEntry(unsigned char *entry, int attr, unsigned long time, int cluster)
{
	fsClear(entry, FS_ENTRY);
	entry[FSENT_ATTR] = (unsigned char)attr;
	fsPut32(entry + FSENT_TIME, time);
	fsPut16(entry + FSENT_CLUSTER, cluster);
}

//--------------------------------------------------------------------------------------------------
// fsys_init
// Desc		: 初期化。ヒープを作って、標準の2つのデバイスを登録する
// Param	: ヒープの先頭
//			: ヒープの終わり（この手前まで使う）
//			: エラー処理関数。0 なら、なし
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_init(unsigned char *top, unsigned char *end, int (*trap)())
{
	FSWORK *work;
	FSDRIVER *driver;
	int result;
	int i;

	work = fsWork();
	fsClear((unsigned char *)work, (int)sizeof(FSWORK));
	result = fsys_m_init(top, end);
	if (result != 0) {
		return (result);
	}
	work->standard = (FSDRIVER *)fsys_malloc((int)sizeof(FSDRIVER) * FS_DRIVE_COUNT);
	work->drives = (FSDRIVE *)fsys_malloc((int)sizeof(FSDRIVE) * FS_DRIVE_COUNT);
	work->files = (FSFILE *)fsys_malloc((int)sizeof(FSFILE) * FS_FILE_COUNT);
	work->curPath = (unsigned char *)fsys_malloc(FS_PATH);
	if ((work->standard == 0) || (work->drives == 0) || (work->files == 0) || (work->curPath == 0)) {
		return (FSERR_NO_MEMORY);
	}
	fsClear((unsigned char *)work->files, (int)sizeof(FSFILE) * FS_FILE_COUNT);
	work->curPath[0] = 0;
	work->magic = FSWORK_MAGIC;

	for (i = 0; i < FS_DRIVE_COUNT; i++) {
		fsDriveInit(&work->drives[i], i);
		driver = &work->standard[i];
		fsClear((unsigned char *)driver, (int)sizeof(FSDRIVER));
		CopyText(driver->name, (const unsigned char *)sDriverName[i]);
		driver->device = (void *)&work->drives[i];
		result = fsys_mount((unsigned char *)sDriverPath[i], driver);
		if (result != 0) {
			return (result);
		}

		// 使えなくても、初期化は成功（使うときに、もう一度調べる）。エラー処理関数は、まだ呼ばない
		fsDriveCheck(&work->drives[i], FSIO_CHECK);
	}
	work->errorTrap = trap;
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsys_mount
// Desc		: ドライバを登録する
// Param	: 受け持つパス
//			: ドライバ
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_mount(unsigned char *path, FSDRIVER *driver)
{
	unsigned char full[FS_PATH];
	FSWORK *work;
	FSDRIVER *other;
	int result;

	work = fsWork();
	if (!IsReady(work)) {
		return (FSERR_UNMOUNTED);
	}
	if ((path == 0) || (driver == 0) || (path[0] != '/')) {
		return (FSERR_PATH);
	}
	result = MakePath(work, path, full);
	if (result != 0) {
		return (result);
	}
	if (full[0] == 0) {
		return (FSERR_PATH);
	}
	other = FindDriver(work, full);
	if ((other != 0) && (other->pathLength == TextSize(full + 1))) {
		return (FSERR_MOUNTED);
	}
	CopyText(driver->path, full + 1);
	driver->pathLength = TextSize(driver->path);
	driver->busy = 0;
	driver->back = 0;
	driver->next = work->drivers;
	if (work->drivers != 0) {
		work->drivers->back = driver;
	}
	work->drivers = driver;
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsys_ctrl
// Desc		: デバイスを直接操作する
// Param	: パス
//			: 番号（CTRL_*）
//			: データ
//			: 長さ
// Return	: 番号ごとの値。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_ctrl(unsigned char *path, int no, unsigned char *buf, int size)
{
	FSTARGET target;
	FSBPB bpb;
	FSDRIVE *drive;
	int result;
	int i;

	result = UseDriver(fsWork(), path, &target);
	if (result != 0) {
		return (result);
	}
	drive = target.drive;
	if (((no == CTRL_IPL_WRITE) || (no == CTRL_BPB_SET)) && (target.driver->busy != 0)) {
		return (FSERR_MOUNT_BUSY);
	}

	switch (no) {
	case CTRL_IPL_READ:
		drive->ready = 0;
		drive->cacheSector = FSCACHE_NONE;
		result = fsLoad(drive, 0);
		if (result != 0) {
			return (result);
		}
		for (i = 0; (i < size) && (i < FS_SECTOR); i++) {
			buf[i] = drive->cache[i];
		}
		return (FS_SECTOR);

	case CTRL_IPL_WRITE:
		if (size > FS_SECTOR) {
			size = FS_SECTOR;
		}
		drive->ready = 0;
		drive->cacheSector = FSCACHE_NONE;
		result = fsLoad(drive, 0);
		if (result != 0) {
			return (result);
		}
		for (i = 0; i < size; i++) {
			drive->cache[i] = buf[i];
		}
		result = fsStore(drive);
		return ((result != 0) ? result : size);

	case CTRL_BPB_GET:
		return (fsDriveParam(drive, (FSBPB *)buf));

	case CTRL_BPB_SET:
		return (fsDriveSetup(drive, (const FSBPB *)buf));

	case CTRL_STATUS:
		result = fsDriveParam(drive, &bpb);
		return (STATUS_READY | ((result == 0) ? STATUS_FORMATTED : 0));		// 電池の印は、付けない（実機）
	}
	return (FSERR_COMMAND);
}
//--------------------------------------------------------------------------------------------------
// fsys_getfsys
// Desc		: パスを受け持つドライバを探す
// Param	: パス
// Return	: ドライバ。なければ 0
//--------------------------------------------------------------------------------------------------
FSDRIVER *fsys_getfsys(unsigned char *path)
{
	unsigned char full[FS_PATH];
	FSWORK *work;

	work = fsWork();
	if (!IsReady(work) || (MakePath(work, path, full) != 0)) {
		return (0);
	}
	return (FindDriver(work, full));
}
//--------------------------------------------------------------------------------------------------
// fsys_format
// Desc		: 論理フォーマット。中身を全部消す
// Param	: パス。デバイスのパスの後ろに、ボリューム名を付けてもよい
//			: 間違いを防ぐための、決まった文字列
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_format(unsigned char *path, unsigned char *id)
{
	unsigned char entry[FS_ENTRY];
	FSTARGET target;
	const unsigned char *name;
	int hasName;
	int result;

	if ((id == 0) || !IsSame(id, (const unsigned char *)sFormatId, (int)sizeof(sFormatId))) {
		return (FSERR_COMMAND);
	}
	result = UseDriver(fsWork(), path, &target);
	if (result != 0) {
		return (result);
	}
	name = target.path + 1 + target.driver->pathLength;
	hasName = (*name == '/');
	if (hasName) {
		name++;
		if (fsMakeKey(name, target.key) != 0) {		// '/' が残っていても、ここでエラーになる
			return (FSERR_PATH);
		}
	}
	if (target.driver->busy != 0) {
		return (FSERR_MOUNT_BUSY);
	}
	result = fsDriveCheck(target.drive, FSIO_WCHECK);
	if (result == 0) {
		result = fsFatFormat(target.drive);
	}
	if ((result == 0) && hasName) {
		NewEntry(entry, FSATTR_VOLUME, fsWork()->time, 0);
		fsEntrySetKey(entry, target.key);
		result = fsDirAdd(target.drive, 0, entry, &target.place);
	}
	return (result);
}
//--------------------------------------------------------------------------------------------------
// fsys_diskfree
// Desc		: 空き容量
// Param	: パス
// Return	: バイト数。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
long fsys_diskfree(unsigned char *path)
{
	FSTARGET target;
	long count;
	int result;

	result = UseDriver(fsWork(), path, &target);
	if (result != 0) {
		return (result);
	}
	if ((target.driver->busy == 0) || !target.drive->ready) {
		result = fsDriveCheck(target.drive, FSIO_CHECK);
		if (result != 0) {
			return (result);
		}
	}
	count = fsFatCount(target.drive);
	return ((count < 0) ? count : (count << (FS_SECTOR_SHIFT + target.drive->param.clusterShift)));
}
//--------------------------------------------------------------------------------------------------
// fsys_getblocks
// Desc		: 論理ブロック（1クラスター）の大きさ
// Param	: パス
// Return	: バイト数。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
long fsys_getblocks(unsigned char *path)
{
	FSTARGET target;
	int result;

	result = UseDriver(fsWork(), path, &target);
	if (result != 0) {
		return (result);
	}
	if ((target.driver->busy == 0) || !target.drive->ready) {
		result = fsDriveCheck(target.drive, FSIO_CHECK);
		if (result != 0) {
			return (result);
		}
	}
	return ((long)FS_SECTOR << target.drive->param.clusterShift);
}
//--------------------------------------------------------------------------------------------------
// fsys_open
// Desc		: ファイルを開く
// Param	: パス
//			: モード（OPEN_*）
// Return	: ハンドル（0〜）。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_open(unsigned char *path, int mode)
{
	FSTARGET target;
	FSWORK *work;
	FSFILE *file;
	int handle;
	int result;

	work = fsWork();
	if (((mode & OPEN_WRITE) == 0) && ((mode & (OPEN_CREATE | OPEN_TRUNCATE | OPEN_EXCLUSIVE)) != 0)) {
		return (FSERR_MODE);
	}
	result = FindTarget(path, &target, ((mode & OPEN_WRITE) != 0) ? FSIO_WCHECK : FSIO_CHECK);
	if ((result != 0) && ((result != FSERR_NO_FILE) || target.isMissing)) {
		return (result);
	}
	for (handle = 0; (handle < FS_FILE_COUNT) && (work->files[handle].driver != 0); handle++) {
	}
	if (handle == FS_FILE_COUNT) {
		return (FSERR_NO_HANDLE);
	}

	if (result == 0) {
		if (IsDir(&target)) {
			return (FSERR_NAME);
		}
		if ((mode & OPEN_EXCLUSIVE) != 0) {
			return (FSERR_EXIST);
		}
	}
	else {
		if ((mode & OPEN_CREATE) == 0) {
			return (FSERR_NO_FILE);
		}
		NewEntry(target.entry, FSATTR_ARCHIVE, work->time, 0);
		fsEntrySetKey(target.entry, target.key);
		result = fsDirAdd(target.drive, target.dir, target.entry, &target.place);
		if (result != 0) {
			return (result);
		}
	}

	file = &work->files[handle];
	fsClear((unsigned char *)file, (int)sizeof(FSFILE));
	file->driver = target.driver;
	file->mode = mode;
	file->place = target.place;
	file->first = fsGet16(target.entry + FSENT_CLUSTER);
	file->size = fsGet32(target.entry + FSENT_SIZE);
	file->time = fsGet32(target.entry + FSENT_TIME);
	if (((mode & OPEN_TRUNCATE) != 0) && ((file->size != 0) || (file->first != 0))) {
		result = CutFile(file);
		if (result != 0) {
			file->driver = 0;
			return (result);
		}
	}
	if ((mode & OPEN_APPEND) != 0) {
		file->pos = file->size;
	}
	target.driver->busy++;
	return (handle);
}
//--------------------------------------------------------------------------------------------------
// fsys_read
// Desc		: ファイルを読む
// Param	: ハンドル
//			: 格納先
//			: バイト数
// Return	: 読んだバイト数。終わりなら 0。1バイトも読めずに失敗したら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_read(int handle, unsigned char *buf, int size)
{
	FSFILE *file;
	FSDRIVE *drive;
	unsigned long sector;
	int cluster;
	int offset;
	int count;
	int done;
	int i;

	file = GetFile(fsWork(), handle);
	if (file == 0) {
		return (FSERR_HANDLE);
	}
	if ((file->mode & OPEN_READ) == 0) {
		return (FSERR_MODE);
	}
	if (size < 0) {
		return (FSERR_PARAM);
	}
	drive = (FSDRIVE *)file->driver->device;
	if ((unsigned long)size > file->size - file->pos) {
		size = (int)(file->size - file->pos);
	}
	done = 0;
	while (done < size) {
		cluster = SeekCluster(file, (int)(file->pos >> (FS_SECTOR_SHIFT + drive->param.clusterShift)), 0);
		if (cluster < 0) {
			return ((done != 0) ? done : cluster);
		}
		sector = fsClusterSector(drive, cluster) + ((file->pos >> FS_SECTOR_SHIFT) & (drive->param.cluster - 1));
		offset = (int)(file->pos & (FS_SECTOR - 1));
		count = FS_SECTOR - offset;
		if (count > size - done) {
			count = size - done;
		}
		if (count == FS_SECTOR) {
			i = fsRead(drive, sector, buf + done, FSIO_READ);
			if (i != 0) {
				return ((done != 0) ? done : i);
			}
		}
		else {
			i = fsLoad(drive, sector);
			if (i != 0) {
				return ((done != 0) ? done : i);
			}
			for (i = 0; i < count; i++) {
				buf[done + i] = drive->cache[offset + i];
			}
		}
		done += count;
		file->pos += count;
	}
	return (done);
}
//--------------------------------------------------------------------------------------------------
// fsys_write
// Desc		: ファイルに書く。長さが 0 なら、今の位置で切り詰める
// Param	: ハンドル
//			: データ
//			: バイト数
// Return	: 書いたバイト数。1バイトも書けずに失敗したら、エラー（いっぱいなら FSERR_DISK_FULL）
//--------------------------------------------------------------------------------------------------
int fsys_write(int handle, unsigned char *buf, int size)
{
	FSFILE *file;
	FSDRIVE *drive;
	unsigned long sector;
	int cluster;
	int offset;
	int count;
	int done;
	int i;

	file = GetFile(fsWork(), handle);
	if (file == 0) {
		return (FSERR_HANDLE);
	}
	if ((file->mode & OPEN_WRITE) == 0) {
		return (FSERR_MODE);
	}
	if (size < 0) {
		return (FSERR_PARAM);
	}
	if (size == 0) {
		return (CutFile(file));
	}
	drive = (FSDRIVE *)file->driver->device;
	done = 0;
	while (done < size) {
		cluster = SeekCluster(file, (int)(file->pos >> (FS_SECTOR_SHIFT + drive->param.clusterShift)), 1);
		if (cluster < 0) {
			return ((done != 0) ? done : cluster);
		}
		sector = fsClusterSector(drive, cluster) + ((file->pos >> FS_SECTOR_SHIFT) & (drive->param.cluster - 1));
		offset = (int)(file->pos & (FS_SECTOR - 1));
		count = FS_SECTOR - offset;
		if (count > size - done) {
			count = size - done;
		}
		if (count == FS_SECTOR) {
			i = fsWrite(drive, sector, buf + done, FSIO_WRITE);
		}
		else {
			i = fsLoad(drive, sector);
			if (i == 0) {
				for (i = 0; i < count; i++) {
					drive->cache[offset + i] = buf[done + i];
				}
				i = fsStore(drive);
			}
		}
		if (i != 0) {
			return ((done != 0) ? done : i);
		}
		done += count;
		file->pos += count;
		if (file->pos > file->size) {
			file->size = file->pos;
		}
		file->isChanged = 1;
		file->isTimeSet = 0;
	}
	return (done);
}
//--------------------------------------------------------------------------------------------------
// fsys_seek
// Desc		: 読み書きの位置を動かす。ファイルの終わりは、超えられない
// Param	: ハンドル
//			: 動かす量
//			: 基準（SEEK_*）
// Return	: 先頭からの位置。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
long fsys_seek(int handle, long offset, int base)
{
	FSFILE *file;

	file = GetFile(fsWork(), handle);
	if (file == 0) {
		return (FSERR_HANDLE);
	}
	if (base == SEEK_CURRENT) {
		offset += (long)file->pos;
	}
	else if (base == SEEK_LAST) {
		offset += (long)file->size;
	}
	else if (base != SEEK_TOP) {
		return (FSERR_MODE);
	}
	if ((offset < 0) || (offset > (long)file->size)) {
		return (FSERR_SEEK);
	}
	file->pos = (unsigned long)offset;
	return (offset);
}
//--------------------------------------------------------------------------------------------------
// fsys_htime
// Desc		: ファイルの日時を、読むか、決める。決めた日時は、そのあとに書き込むと、なかったことになる
// Param	: ハンドル
//			: 日時。-1 なら、読む
// Return	: 読むときは、日時。決めるときは 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
long fsys_htime(int handle, long time)
{
	FSFILE *file;

	file = GetFile(fsWork(), handle);
	if (file == 0) {
		return (FSERR_HANDLE);
	}
	if ((unsigned long)time == TIME_READ) {
		return ((long)file->time);
	}
	if ((file->mode & OPEN_WRITE) == 0) {
		return (FSERR_MODE);
	}
	file->time = (unsigned long)time;
	file->isTimeSet = 1;
	file->isChanged = 1;
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsys_close
// Desc		: ファイルを閉じる。書き込んでいれば、大きさと日時を、ディレクトリに書く
// Param	: ハンドル
// Return	: 0。失敗なら、エラー（ハンドルは、閉じている）
//--------------------------------------------------------------------------------------------------
int fsys_close(int handle)
{
	FSFILE *file;
	int result;

	file = GetFile(fsWork(), handle);
	if (file == 0) {
		return (FSERR_HANDLE);
	}
	result = 0;
	if (file->place.sector == 0) {		// 開いている間に、消された
		result = fsFatFree((FSDRIVE *)file->driver->device, file->first);
	}
	else if (file->isChanged) {
		result = WriteEntry(file);
	}
	file->driver->busy--;
	file->driver = 0;
	return (result);
}
//--------------------------------------------------------------------------------------------------
// fsys_delete
// Desc		: ファイルを消す。ディレクトリは、消せない
// Param	: パス
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_delete(unsigned char *path)
{
	FSTARGET target;
	FSFILE *file;
	int cluster;
	int result;

	result = FindTarget(path, &target, FSIO_WCHECK);
	if (result != 0) {
		return (result);
	}
	if (IsDir(&target)) {
		return (FSERR_NAME);
	}

	// 開いているハンドルは、空のファイルにしておく。閉じても、ディレクトリには書かない。
	// 書いている途中なら、先頭のクラスターは、まだディレクトリに書かれていない
	cluster = fsGet16(target.entry + FSENT_CLUSTER);
	for (file = FindOpen(fsWork(), &target); file != 0; file = FindOpen(fsWork(), &target)) {
		if (cluster == 0) {
			cluster = file->first;
		}
		file->first = 0;
		file->cluster = 0;
		file->size = 0;
		file->pos = 0;
		file->place.sector = 0;
	}

	// 先に名前を消す。途中で止まっても、空きにしたクラスターを、ファイルが指していることはない
	result = fsDirWrite(target.drive, &target.place, 0);
	if (result == 0) {
		result = fsFatFree(target.drive, cluster);
	}
	return (result);
}
//--------------------------------------------------------------------------------------------------
// fsys_rename
// Desc		: ファイルかディレクトリの、名前を変える
// Param	: 今のパス
//			: 新しい名前（パスは含まない）
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_rename(unsigned char *path, unsigned char *name)
{
	unsigned char key[FS_KEY];
	unsigned char other[FS_ENTRY];
	FSTARGET target;
	FSPLACE place;
	int result;

	if (name == 0) {
		return (FSERR_NAME);
	}
	result = fsMakeKey(name, key);			// '/' は、使えない文字なので、ここでエラーになる
	if (result == 0) {
		result = FindTarget(path, &target, FSIO_WCHECK);
	}
	if (result != 0) {
		return (result);
	}
	if (target.isRoot) {
		return (FSERR_NAME);
	}
	if (IsDir(&target)) {
		if ((target.driver == fsWork()->curDriver) && (DirCluster(&target) == target.drive->param.curCluster)) {
			return (FSERR_CUR_DIR);
		}
	}
	else if (FindOpen(fsWork(), &target) != 0) {
		return (FSERR_BUSY);
	}
	result = fsDirFind(target.drive, target.dir, key, other, &place);
	if (result != FSERR_NO_FILE) {
		return ((result == 0) ? FSERR_EXIST : result);
	}
	fsEntrySetKey(target.entry, key);
	return (fsDirWrite(target.drive, &target.place, target.entry));
}
//--------------------------------------------------------------------------------------------------
// fsys_mkdir
// Desc		: ディレクトリを作る
// Param	: パス
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_mkdir(unsigned char *path)
{
	unsigned char entry[FS_ENTRY];
	FSTARGET target;
	FSDRIVE *drive;
	unsigned long sector;
	unsigned long time;
	int cluster;
	int result;
	int i;

	result = FindTarget(path, &target, FSIO_WCHECK);
	if ((result != FSERR_NO_FILE) || target.isMissing) {
		return ((result == 0) ? FSERR_EXIST : result);
	}
	drive = target.drive;
	time = fsWork()->time;
	cluster = fsFatAlloc(drive, 0);
	if (cluster < 0) {
		return (cluster);
	}

	// 中身は、"."（自分）と ".."（親）だけ
	sector = fsClusterSector(drive, cluster);
	for (i = (int)drive->param.cluster - 1; i >= 0; i--) {
		drive->cacheSector = sector + i;
		fsClear(drive->cache, FS_SECTOR);
		if (i == 0) {
			NewEntry(drive->cache, FSATTR_DIR, time, cluster);
			NewEntry(drive->cache + FS_ENTRY, FSATTR_DIR, time, target.dir);
			for (result = 0; result < FSENT_ATTR; result++) {
				drive->cache[result] = ' ';
				drive->cache[FS_ENTRY + result] = ' ';
			}
			drive->cache[0] = '.';
			drive->cache[FS_ENTRY] = '.';
			drive->cache[FS_ENTRY + 1] = '.';
		}
		result = fsStore(drive);
		if (result != 0) {
			break;
		}
	}
	if (result == 0) {
		NewEntry(entry, FSATTR_DIR, time, cluster);
		fsEntrySetKey(entry, target.key);
		result = fsDirAdd(drive, target.dir, entry, &target.place);
	}
	if (result != 0) {
		fsFatFree(drive, cluster);
	}
	return (result);
}
//--------------------------------------------------------------------------------------------------
// fsys_rmdir
// Desc		: ディレクトリを消す。中にファイルがあれば、エラー
// Param	: パス
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_rmdir(unsigned char *path)
{
	unsigned char entry[FS_ENTRY];
	FSTARGET target;
	FSPLACE place;
	int cluster;
	int result;
	int index;

	result = FindTarget(path, &target, FSIO_WCHECK);
	if (result != 0) {
		return (result);
	}
	if (target.isRoot || !IsDir(&target)) {
		return (FSERR_PATH);
	}
	cluster = DirCluster(&target);
	if ((target.driver == fsWork()->curDriver) && (cluster == target.drive->param.curCluster)) {
		return (FSERR_CUR_DIR);
	}
	for (index = 0; ; index++) {
		result = fsDirRead(target.drive, cluster, index, entry, &place);
		if ((result == 1) || (result == FSERR_NO_FILE)) {
			break;
		}
		if (result < 0) {
			return (result);
		}
		if ((result == 0) && (entry[0] != '.')) {
			return (FSERR_EXIST);
		}
	}
	result = fsDirWrite(target.drive, &target.place, 0);
	if (result == 0) {
		result = fsFatFree(target.drive, cluster);
	}
	return (result);
}
//--------------------------------------------------------------------------------------------------
// fsys_chdir
// Desc		: カレントディレクトリを変える
// Param	: パス
// Return	: 0。失敗なら、エラー（カレントディレクトリは、前のまま）
//--------------------------------------------------------------------------------------------------
int fsys_chdir(unsigned char *path)
{
	FSTARGET target;
	FSWORK *work;
	FSPARAM *param;
	const unsigned char *name;
	int result;
	int i;

	work = fsWork();
	target.driver = 0;
	if (IsReady(work) && (MakePath(work, path, target.path) == 0) && (target.path[0] == 0)) {
		// 一番上。カレントディレクトリをなくす
	}
	else {
		result = FindTarget(path, &target, FSIO_CHECK);
		if (result != 0) {
			return (result);
		}
		if (!IsDir(&target)) {
			return (FSERR_PATH);
		}
	}

	if (work->curDriver != 0) {
		param = (FSPARAM *)work->curDriver->device;
		param->curCluster = 0;
		param->curName[0] = 0;
		work->curDriver->busy--;
	}
	work->curDriver = target.driver;
	CopyText(work->curPath, target.path);
	if (target.driver != 0) {
		param = &target.drive->param;
		param->curCluster = (unsigned short)DirCluster(&target);
		name = target.path + 1 + target.driver->pathLength;
		for (i = 0; (i < (int)sizeof(param->curName) - 1) && (name[i] != 0); i++) {
			param->curName[i] = name[i];
		}
		param->curName[i] = 0;
		target.driver->busy++;
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsys_curdir
// Desc		: カレントディレクトリの絶対パス。ないときは "/"
// Param	: 格納先（FS_PATH バイト）
// Return	: 0
//--------------------------------------------------------------------------------------------------
int fsys_curdir(unsigned char *buf)
{
	FSWORK *work;

	work = fsWork();
	buf[0] = '/';
	buf[1] = 0;
	if (IsReady(work) && (work->curDriver != 0)) {
		CopyText(buf, work->curPath);
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// NextDriver
// Desc		: 一番上の検索を続ける。標準の2つと、そのあとに登録したものを、この順で返す
// Param	: 検索の情報
// Return	: 0。なければ FSERR_NO_FILE
//--------------------------------------------------------------------------------------------------
static int NextDriver(FSFIND *find)
{
	FSWORK *work;
	FSSEARCH *search;
	FSDRIVER *driver;
	int i;

	// 登録したものは、新しい順につながっているので、古いほうから数える
	work = fsWork();
	search = (FSSEARCH *)find->work;
	for (;;) {
		for (driver = work->drivers; (driver != 0) && (driver->next != 0); driver = driver->next) {
		}
		for (i = 0; (i < search->index) && (driver != 0); i++) {
			driver = driver->back;
		}
		if (driver == 0) {
			return (FSERR_NO_FILE);
		}
		search->index++;
		for (i = 0; (driver->path[i] != 0) && (driver->path[i] != '/'); i++) {
		}
		if ((driver->path[i] == 0) && (i < find->nameMax) && fsMatch(search->pattern, driver->path)) {
			break;
		}
	}
	CopyText(find->name, driver->path);
	find->attr = FSATTR_DIR | FSATTR_SYSTEM;
	find->time = 0;
	find->size = 0;
	return (0);
}
//--------------------------------------------------------------------------------------------------
// NextFile
// Desc		: 検索を続ける
// Param	: 検索の情報
// Return	: 0。なければ FSERR_NO_FILE。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int NextFile(FSFIND *find)
{
	unsigned char entry[FS_ENTRY];
	unsigned char name[FS_NAME_STR];
	FSSEARCH *search;
	FSPLACE place;
	int result;

	search = (FSSEARCH *)find->work;
	if (search->isTop) {
		return (NextDriver(find));
	}
	for (;;) {
		result = fsDirRead((FSDRIVE *)find->driver->device, search->dir, search->index, entry, &place);
		if (result == 1) {
			return (FSERR_NO_FILE);
		}
		if (result < 0) {
			return (result);
		}
		search->index++;
		if (result != 0) {
			continue;
		}
		fsEntryName(entry, name);
		if (entry[0] == '.') {			// "." と ".."
			name[0] = '.';
			name[1] = (entry[1] == '.') ? '.' : 0;
			name[2] = 0;
		}
		if (fsMatch(search->pattern, name)) {
			break;
		}
	}
	CopyText(find->name, name);
	find->attr = entry[FSENT_ATTR];
	find->time = (long)fsGet32(entry + FSENT_TIME);
	find->size = 0;
	if ((find->attr & (FSATTR_DIR | FSATTR_VOLUME)) == 0) {
		find->size = (long)fsGet32(entry + FSENT_SIZE);
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsys_ffiles
// Desc		: ファイルの検索を始める
// Param	: 検索の情報の格納先
//			: パス。ファイル名には、ワイルドカード（* と ?）が使える。最後の '/' は、ないのと同じ
// Return	: 0。なければ FSERR_NO_FILE。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_ffiles(FSFIND *find, unsigned char *path)
{
	unsigned char full[FS_PATH];
	FSTARGET target;
	FSSEARCH *search;
	FSWORK *work;
	const unsigned char *pattern;
	int size;
	int result;

	find->active = 0;
	work = fsWork();
	if (!IsReady(work)) {
		return (FSERR_UNMOUNTED);
	}
	result = MakePath(work, path, full);
	if (result != 0) {
		return (result);
	}
	if (full[0] == 0) {
		return (FSERR_NO_FILE);
	}

	// 最後の名前を、ワイルドカードとして、切り離す
	size = TextSize(full);
	while (full[size - 1] != '/') {
		size--;
	}
	pattern = full + size;
	full[size - 1] = 0;
	if (TextSize(pattern) >= FS_NAME_STR) {
		return (FSERR_NAME_LONG);
	}
	if (TextSize(full) + FS_NAME_STR > FS_PATH) {
		return (FSERR_PATH_LONG);
	}

	search = (FSSEARCH *)find->work;
	search->isTop = (full[0] == 0);
	search->dir = 0;
	search->index = 0;
	CopyText(search->pattern, pattern);
	find->driver = 0;
	if (search->isTop) {
		find->path[0] = 0;
		find->userPath = find->path;
	}
	else {
		result = FindTarget(full, &target, FSIO_CHECK);
		if (result != 0) {
			return (result);
		}
		if (!IsDir(&target)) {
			return (FSERR_PATH);
		}
		search->dir = DirCluster(&target);
		find->driver = target.driver;
		CopyText(find->path, full + 1);
		find->userPath = find->path + target.driver->pathLength;
		if (*find->userPath == '/') {
			find->userPath++;
		}
	}
	size = TextSize(find->path) + 1;
	find->name = find->path + size;
	find->nameMax = FS_PATH - size;
	result = NextFile(find);
	if (result == 0) {
		find->active = search->isTop ? FSFIND_ROOT : FSFIND_DIR;
		if (find->driver != 0) {
			find->driver->busy++;
		}
	}
	return (result);
}
//--------------------------------------------------------------------------------------------------
// fsys_nfiles
// Desc		: 次のファイルを探す
// Param	: 検索の情報
// Return	: 0。なければ FSERR_NO_FILE。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
int fsys_nfiles(FSFIND *find)
{
	if (!find->active) {
		return (FSERR_NO_FILE);
	}
	return (NextFile(find));
}
//--------------------------------------------------------------------------------------------------
// fsys_efiles
// Desc		: 検索を終わる
// Param	: 検索の情報
// Return	: 0
//--------------------------------------------------------------------------------------------------
int fsys_efiles(FSFIND *find)
{
	if (find->active) {
		find->active = 0;
		if (find->driver != 0) {
			find->driver->busy--;
		}
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsys_datetime
// Desc		: 内部日付を、読むか、決める
// Param	: 日時。-1 なら、読む
// Return	: 今の（決めるときは、前の）日時
//--------------------------------------------------------------------------------------------------
unsigned long fsys_datetime(unsigned long time)
{
	FSWORK *work;
	unsigned long old;

	work = fsWork();
	old = work->time;
	if (time != TIME_READ) {
		work->time = time;
	}
	return (old);
}
