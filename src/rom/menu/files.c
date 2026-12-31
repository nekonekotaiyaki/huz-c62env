//--------------------------------------------------------------------------------------------------
// File		: files.c
// Desc		: ファイルメンテナンス。バックアップメモリの中身を、ゲームごとに整理する
//
// 上下で選んで、Ⅰ か RUN で、することを選ぶ。左右で内蔵とカードを切り替える。Ⅱ か SELECT でメニューに戻る。
// ゲームは、ルートに、自分のディレクトリを1つ作る約束なので、ディレクトリを、中のファイルごと、1つのものとして扱う。
// 約束にない、ルートのファイルも扱う。ディレクトリの中のディレクトリは、扱わない（コピーも削除もしない）
//
// ファイルシステム（fsys）の状態は、gp - 0x8000 に置かれる。アプリの中では FILELIB.A の領域だが、この ROM では、
// スタックの始まりより 64KB 下（0x1F0000）になる。ヒープは、スタックに置く
//--------------------------------------------------------------------------------------------------
#include "files.h"
#include "fsys.h"
#include "pad.h"
#include "sprite.h"
#include "text.h"
#include "video.h"

// 画面の割り付け（タイル）
#define	PLATE_H				(2)
#define	HEAD_COL			(4)			// 内蔵かカードかと、空き
#define	HEAD_ROW			(3)
#define	LIST_COL			(4)
#define	LIST_ROW			(6)
#define	LIST_W				(26)
#define	LIST_LINES			(9)
#define	MENU_COL			(10)		// することの一覧。選んでいるものの下に出す
#define	MENU_ROW			(10)
#define	MENU_W				(12)
#define	MENU_LINES			(4)
#define	GUIDE_ROW			(26)
#define	GUIDE_W				(32)
#define	GUIDE_H				(3)

// 使うタイル
#define	GUIDE_TILE			(1)
#define	HEAD_TILE			(GUIDE_TILE + (GUIDE_W * GUIDE_H))
#define	LIST_LINE_TILES		(LIST_W * PLATE_H)
#define	LIST_TILE			(HEAD_TILE + LIST_LINE_TILES)
#define	MENU_LINE_TILES		(MENU_W * PLATE_H)
#define	MENU_TILE			(LIST_TILE + (LIST_LINES * LIST_LINE_TILES))

// 1行の字の数（半角）。名前、間、大きさ
#define	LINE_NAME			(FS_NAME_STR - 1)
#define	LINE_NUMBER			(5)
#define	LINE_SIZE			(LINE_NAME + 1 + LINE_NUMBER + 2)	// 終わりの "KB" を含む

// スプライト。選んでいる行の左に、機関車を置く
#define	SPR_LOCO			(0)
#define	SPR_COUNT			(4)
#define	SPR_HIDDEN_Y		(VIDEO_H)
#define	LOCO_X				(1)
#define	LOCO_Y				(-9)		// 行の上端から
#define	LOCO_STEP_FRAMES	(8)

#define	DRIVE_SRAM			(0)
#define	DRIVE_CARD			(1)
#define	DRIVE_COUNT			(2)
static const char *const sDrivePath[DRIVE_COUNT] = { "/SRAM", "/CARD" };
static const char *const sDriveName[DRIVE_COUNT] = { "内蔵　", "カード" };

// することの一覧
#define	ACTION_COPY			(0)
#define	ACTION_DELETE		(1)
#define	ACTION_FORMAT		(2)
#define	ACTION_CANCEL		(3)
#define	ACTION_YES			(4)
static const char *const sActions[] = { "コピー", "削除", "初期化", "やめる", "はい" };

#define	OPEN_READ			(0x0001)
#define	OPEN_WRITE			(0x0002)
#define	OPEN_NEW			(0x0A02)	// 書き込み、作る、あればエラー
#define	CTRL_BPB_GET		(7)
#define	CTRL_BPB_SET		(8)

#define	ITEM_MAX			(260)		// ルートの項目の数の上限（1MB のカード）
#define	HEAP_SIZE			(4096)
#define	BUFFER_SIZE			(1024)

#define	ERROR_NESTED		(-100)		// ディレクトリの中に、ディレクトリがある

typedef struct {
	unsigned char	name[FS_NAME_STR];
	unsigned char	isDir;
	unsigned long	time;
	long			bytes;			// 使っている量（ブロック単位）。-1 なら、扱えない
} FILEITEM;

// 状態。スタックに置く
typedef struct {
	int				drive;
	int				state;			// 0 なら使える。ほかは、エラー
	long			freeBytes;
	long			block;			// 1ブロックのバイト数
	int				count;
	int				cursor;
	int				top;			// 一覧の一番上に出しているもの
	FILEITEM		items[ITEM_MAX];
	unsigned char	heap[HEAP_SIZE];
	unsigned char	buffer[BUFFER_SIZE];
} FILES;

static void ShowGuide(const char *text);
static char *PutText(char *p, const char *text);
static char *PutKb(char *p, long bytes);
static char *PutPath(char *p, int drive, const unsigned char *dir, const unsigned char *name);
static long RoundUp(long bytes, long block);
static long DirBytes(int drive, const FILEITEM *item, long block);
static void ReadDrive(FILES *f, int drive);
static void ShowHead(const FILES *f);
static void ShowList(FILES *f);
static void ShowItem(const FILES *f, int line, int i);
static void ShowAll(FILES *f);
static void ShowSelected(const FILES *f);
static void HideSprites(void);
static int SelectAction(const int *actions, int count, const char *guide);
static int Confirm(const FILES *f, const char *guide);
static void WaitButton(const char *guide);
static int CopyFile(FILES *f, char *from, char *to, unsigned long time);
static int DeleteItem(int drive, const FILEITEM *item);
static int CopyItem(FILES *f, const FILEITEM *item);
static int FormatDrive(int drive);
static void DoCopy(FILES *f);
static void DoDelete(FILES *f);
static void DoFormat(FILES *f);
static void DoAction(FILES *f);

//--------------------------------------------------------------------------------------------------
// ShowGuide
// Desc		: 一番下の板に、説明を出す
// Param	: 文字列
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowGuide(const char *text)
{
	textPlate(0, GUIDE_ROW, GUIDE_W, GUIDE_H, GUIDE_TILE, TEXT_WHITE, text);
}
//--------------------------------------------------------------------------------------------------
// PutText
// Desc		: 文字列を写す
// Param	: 書く先
//			: 文字列
// Return	: 次に書く位置（終わりの 0 を置いた所）
//--------------------------------------------------------------------------------------------------
static char *PutText(char *p, const char *text)
{
	while (*text != 0) {
		*p++ = *text++;
	}
	*p = 0;
	return (p);
}
//--------------------------------------------------------------------------------------------------
// PutKb
// Desc		: 大きさを、KB の文字にする。端数は切り上げる
// Param	: 書く先
//			: バイト数。負の数なら、空白
// Return	: 次に書く位置（終わりの 0 を置いた所）
//--------------------------------------------------------------------------------------------------
static char *PutKb(char *p, long bytes)
{
	long value;
	int i;

	value = (bytes + 1023) / 1024;
	for (i = LINE_NUMBER - 1; i >= 0; i--) {
		p[i] = (char)(((bytes < 0) || ((value == 0) && (i < LINE_NUMBER - 1))) ? ' ' : ('0' + (value % 10)));
		value /= 10;
	}
	return (PutText(p + LINE_NUMBER, (bytes < 0) ? "  " : "KB"));
}
//--------------------------------------------------------------------------------------------------
// PutPath
// Desc		: パスを作る
// Param	: 書く先（FS_PATH バイト）
//			: 内蔵かカードか
//			: ルートの項目の名前。0 なら、なし
//			: その中の名前。0 なら、なし
// Return	: 次に書く位置（終わりの 0 を置いた所）
//--------------------------------------------------------------------------------------------------
static char *PutPath(char *p, int drive, const unsigned char *dir, const unsigned char *name)
{
	p = PutText(p, sDrivePath[drive]);
	if (dir != 0) {
		p = PutText(p, "/");
		p = PutText(p, (const char *)dir);
	}
	if (name != 0) {
		p = PutText(p, "/");
		p = PutText(p, (const char *)name);
	}
	return (p);
}
//--------------------------------------------------------------------------------------------------
// RoundUp
// Desc		: ブロック単位に切り上げる
// Param	: バイト数
//			: 1ブロックのバイト数
// Return	: バイト数
//--------------------------------------------------------------------------------------------------
static long RoundUp(long bytes, long block)
{
	return (((bytes + block - 1) / block) * block);
}
//--------------------------------------------------------------------------------------------------
// DirBytes
// Desc		: 項目が使っている量。ディレクトリなら、中のファイルと、ディレクトリ自身を含む
// Param	: 内蔵かカードか
//			: 項目
//			: 1ブロックのバイト数
// Return	: バイト数。中にディレクトリがあれば ERROR_NESTED。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static long DirBytes(int drive, const FILEITEM *item, long block)
{
	char path[FS_PATH];
	FSFIND find;
	long total;
	long entries;
	int result;

	total = 0;
	entries = 0;
	PutPath(path, drive, item->name, (const unsigned char *)"*.*");
	result = fsys_ffiles(&find, (unsigned char *)path);
	while (result == 0) {
		entries += FS_ENTRY;
		if ((find.attr & FSATTR_DIR) == 0) {
			total += RoundUp(find.size, block);
		}
		else if (find.name[0] != '.') {
			result = ERROR_NESTED;
			break;
		}
		result = fsys_nfiles(&find);
	}
	fsys_efiles(&find);
	return ((result == FSERR_NO_FILE) ? (total + RoundUp(entries, block)) : result);
}
//--------------------------------------------------------------------------------------------------
// ReadDrive
// Desc		: 中身を調べて、一覧を作る。選んでいる所は、できるだけ変えない
// Param	: 状態
//			: 内蔵かカードか
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ReadDrive(FILES *f, int drive)
{
	char path[FS_PATH];
	FSFIND find;
	FILEITEM *item;
	int result;
	int i;

	if (f->drive != drive) {
		f->drive = drive;
		f->cursor = 0;
		f->top = 0;
	}
	f->count = 0;
	PutPath(path, drive, 0, 0);
	f->block = fsys_getblocks((unsigned char *)path);
	f->state = (f->block < 0) ? (int)f->block : 0;
	if (f->state != 0) {
		return;
	}
	f->freeBytes = fsys_diskfree((unsigned char *)path);
	if (f->freeBytes < 0) {
		f->state = (int)f->freeBytes;
		return;
	}

	PutPath(path, drive, 0, (const unsigned char *)"*.*");
	result = fsys_ffiles(&find, (unsigned char *)path);
	while ((result == 0) && (f->count < ITEM_MAX)) {
		if ((find.attr & FSATTR_VOLUME) == 0) {
			item = &f->items[f->count];
			PutText((char *)item->name, (const char *)find.name);
			item->isDir = (unsigned char)((find.attr & FSATTR_DIR) != 0);
			item->time = (unsigned long)find.time;
			item->bytes = RoundUp(find.size, f->block);
			f->count++;
		}
		result = fsys_nfiles(&find);
	}
	fsys_efiles(&find);
	for (i = 0; i < f->count; i++) {
		item = &f->items[i];
		if (item->isDir) {
			item->bytes = DirBytes(drive, item, f->block);
			if (item->bytes < 0) {
				item->bytes = -1;
			}
		}
	}
	if (f->cursor >= f->count) {
		f->cursor = (f->count > 0) ? (f->count - 1) : 0;
	}
}
//--------------------------------------------------------------------------------------------------
// ShowHead
// Desc		: 内蔵かカードかと、空きを出す
// Param	: 状態
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowHead(const FILES *f)
{
	char text[40];
	char *p;

	p = PutText(text, "← ");
	p = PutText(p, sDriveName[f->drive]);
	if (f->state == 0) {
		p = PutText(p, "  空き");
		p = PutKb(p, f->freeBytes);
	}
	PutText(p, " →");
	textPlate(HEAD_COL, HEAD_ROW, LIST_W, PLATE_H, HEAD_TILE, TEXT_YELLOW, text);
}
//--------------------------------------------------------------------------------------------------
// ShowItem
// Desc		: 一覧の1行を出す。選んでいるものは黄色
// Param	: 状態
//			: 何行目に出すか
//			: 項目の番号
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowItem(const FILES *f, int line, int i)
{
	// 真ん中に寄るので、どの行も同じ長さにして、左をそろえる

	char text[LINE_SIZE + 1];
	char *p;

	p = PutText(text, (const char *)f->items[i].name);
	while (p < text + LINE_NAME + 1) {
		*p++ = ' ';
	}
	PutKb(p, f->items[i].bytes);
	textPlate(LIST_COL, LIST_ROW + (line * PLATE_H), LIST_W, PLATE_H, LIST_TILE + (line * LIST_LINE_TILES),
		(i == f->cursor) ? TEXT_YELLOW : TEXT_WHITE, text);
}
//--------------------------------------------------------------------------------------------------
// ShowList
// Desc		: 一覧を出す。入りきらなければ、選んでいるものが見えるようにずらす
// Param	: 状態
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowList(FILES *f)
{
	int line;

	if (f->cursor < f->top) {
		f->top = f->cursor;
	}
	if (f->cursor >= f->top + LIST_LINES) {
		f->top = f->cursor - LIST_LINES + 1;
	}
	if ((f->top > 0) && (f->top + LIST_LINES > f->count)) {
		f->top = (f->count > LIST_LINES) ? (f->count - LIST_LINES) : 0;
	}
	for (line = 0; (line < LIST_LINES) && (f->top + line < f->count); line++) {
		ShowItem(f, line, f->top + line);
	}
}
//--------------------------------------------------------------------------------------------------
// ShowAll
// Desc		: 画面を全部出し直す
// Param	: 状態
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowAll(FILES *f)
{
	const char *text;

	textClear();
	ShowHead(f);
	ShowList(f);
	text = 0;
	if (f->state == FSERR_NOT_FORMAT) {
		text = "初期化されていません";
	}
	else if (f->state != 0) {
		text = "使えません";
	}
	else if (f->count == 0) {
		text = "何も入っていません";
	}
	if (text != 0) {
		textPlate(LIST_COL, LIST_ROW, LIST_W, PLATE_H, LIST_TILE, TEXT_WHITE, text);
	}
	ShowGuide("I 選ぶ II 戻る ←→ 内蔵・カード");
}
//--------------------------------------------------------------------------------------------------
// ShowSelected
// Desc		: 選んでいるものだけを残した画面にする。することの一覧を、この下に出す
// Param	: 状態
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowSelected(const FILES *f)
{
	textClear();
	ShowHead(f);
	if (f->count > 0) {
		ShowItem(f, 0, f->cursor);
	}
}
//--------------------------------------------------------------------------------------------------
// HideSprites
// Desc		: スプライトを全部、画面の外に出す
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void HideSprites(void)
{
	int i;

	for (i = 0; i < SPR_COUNT; i++) {
		videoSprite(i, 0, SPR_HIDDEN_Y, 0, SPRITE_ATTR);
	}
}
//--------------------------------------------------------------------------------------------------
// SelectAction
// Desc		: することを選んでもらう。始めは、一番上を選んでいる
// Param	: 並べるもの（ACTION_*）
//			: その数（MENU_LINES まで）
//			: 一番下に出す説明
// Return	: 選んだもの。Ⅱ か SELECT なら ACTION_CANCEL
//--------------------------------------------------------------------------------------------------
static int SelectAction(const int *actions, int count, const char *guide)
{
	int cursor;
	int shown;
	int trigger;
	int i;

	ShowGuide(guide);
	cursor = 0;
	shown = -1;
	for (;;) {
		if (cursor != shown) {
			shown = cursor;
			for (i = 0; i < count; i++) {
				textPlate(MENU_COL, MENU_ROW + (i * PLATE_H), MENU_W, PLATE_H, MENU_TILE + (i * MENU_LINE_TILES),
					(i == cursor) ? TEXT_YELLOW : TEXT_WHITE, sActions[actions[i]]);
			}
		}
		videoWaitVblank();
		padUpdate();
		trigger = padTrigger();
		if ((trigger & (PAD_1 | PAD_RUN)) != 0) {
			return (actions[cursor]);
		}
		if ((trigger & (PAD_2 | PAD_SELECT)) != 0) {
			return (ACTION_CANCEL);
		}
		if (((trigger & PAD_UP) != 0) && (cursor > 0)) {
			cursor--;
		}
		else if (((trigger & PAD_DOWN) != 0) && (cursor < count - 1)) {
			cursor++;
		}
	}
}
//--------------------------------------------------------------------------------------------------
// Confirm
// Desc		: 本当にしてよいかを聞く。始めは「やめる」を選んでいる
// Param	: 状態
//			: 一番下に出す説明
// Return	: 0 以外なら、してよい
//--------------------------------------------------------------------------------------------------
static int Confirm(const FILES *f, const char *guide)
{
	static const int sConfirm[] = { ACTION_CANCEL, ACTION_YES };

	ShowSelected(f);
	return (SelectAction(sConfirm, 2, guide) == ACTION_YES);
}
//--------------------------------------------------------------------------------------------------
// WaitButton
// Desc		: 結果を出して、ボタンが押されるのを待つ
// Param	: 一番下に出す説明
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void WaitButton(const char *guide)
{
	ShowGuide(guide);
	do {
		videoWaitVblank();
		padUpdate();
	} while (padTrigger() == 0);
}
//--------------------------------------------------------------------------------------------------
// CopyFile
// Desc		: ファイルを1つコピーする。日時も同じにする
// Param	: 状態
//			: 元のパス
//			: 先のパス。あれば、エラー
//			: 日時
// Return	: 0。失敗なら、エラー（先のファイルは、途中まで残ることがある）
//--------------------------------------------------------------------------------------------------
static int CopyFile(FILES *f, char *from, char *to, unsigned long time)
{
	int source;
	int target;
	int size;
	int done;
	int result;

	source = fsys_open((unsigned char *)from, OPEN_READ);
	if (source < 0) {
		return (source);
	}
	target = fsys_open((unsigned char *)to, OPEN_NEW);
	if (target < 0) {
		fsys_close(source);
		return (target);
	}
	result = 0;
	for (;;) {
		size = fsys_read(source, f->buffer, BUFFER_SIZE);
		if (size <= 0) {
			result = size;
			break;
		}
		done = fsys_write(target, f->buffer, size);
		if (done != size) {
			result = (done < 0) ? done : FSERR_DISK_FULL;
			break;
		}
	}
	fsys_htime(target, (long)time);
	fsys_close(source);
	done = fsys_close(target);
	return ((result != 0) ? result : done);
}
//--------------------------------------------------------------------------------------------------
// DeleteItem
// Desc		: 項目を消す。ディレクトリなら、中のファイルも消す
// Param	: 内蔵かカードか
//			: 項目
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int DeleteItem(int drive, const FILEITEM *item)
{
	char path[FS_PATH];
	FSFIND find;
	int result;

	PutPath(path, drive, item->name, 0);
	if (!item->isDir) {
		return (fsys_delete((unsigned char *)path));
	}

	PutPath(path, drive, item->name, (const unsigned char *)"*.*");
	result = fsys_ffiles(&find, (unsigned char *)path);
	while (result == 0) {
		if ((find.attr & FSATTR_DIR) == 0) {
			PutPath(path, drive, item->name, find.name);
			result = fsys_delete((unsigned char *)path);
			if (result != 0) {
				break;
			}
		}
		result = fsys_nfiles(&find);
	}
	fsys_efiles(&find);
	if (result != FSERR_NO_FILE) {
		return (result);
	}
	PutPath(path, drive, item->name, 0);
	return (fsys_rmdir((unsigned char *)path));
}
//--------------------------------------------------------------------------------------------------
// CopyItem
// Desc		: 項目を、内蔵とカードの、もう片方へコピーする。途中で失敗したら、作りかけのものを消す
// Param	: 状態
//			: 項目
// Return	: 0。同じ名前があれば FSERR_EXIST。空きが足りなければ FSERR_DISK_FULL。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int CopyItem(FILES *f, const FILEITEM *item)
{
	char from[FS_PATH];
	char to[FS_PATH];
	FSFIND find;
	unsigned long now;
	long size;
	int target;
	int result;

	// 先に、空きを確かめる。先の1ブロックの大きさは、元と違うことがある
	target = DRIVE_COUNT - 1 - f->drive;
	PutPath(to, target, 0, 0);
	size = fsys_getblocks((unsigned char *)to);
	if (size < 0) {
		return ((int)size);
	}
	size = item->isDir ? DirBytes(f->drive, item, size) : RoundUp(item->bytes, size);
	if (size < 0) {
		return ((int)size);
	}
	if (size > fsys_diskfree((unsigned char *)to)) {
		return (FSERR_DISK_FULL);
	}

	PutPath(from, f->drive, item->name, 0);
	PutPath(to, target, item->name, 0);
	if (!item->isDir) {
		result = CopyFile(f, from, to, item->time);
	}
	else {
		now = fsys_datetime(item->time);		// ディレクトリの日時は、作ったときの内部日付になる
		result = fsys_mkdir((unsigned char *)to);
		fsys_datetime(now);
		if (result != 0) {
			return (result);
		}
		PutPath(from, f->drive, item->name, (const unsigned char *)"*.*");
		result = fsys_ffiles(&find, (unsigned char *)from);
		while (result == 0) {
			if ((find.attr & FSATTR_DIR) == 0) {
				PutPath(from, f->drive, item->name, find.name);
				PutPath(to, target, item->name, find.name);
				result = CopyFile(f, from, to, (unsigned long)find.time);
				if (result != 0) {
					break;
				}
			}
			result = fsys_nfiles(&find);
		}
		fsys_efiles(&find);
		result = (result == FSERR_NO_FILE) ? 0 : result;
	}
	if ((result != 0) && (result != FSERR_EXIST)) {
		DeleteItem(target, item);
	}
	return (result);
}
//--------------------------------------------------------------------------------------------------
// FormatDrive
// Desc		: 初期化する。物理フォーマットのあと、論理フォーマット
// Param	: 内蔵かカードか
// Return	: 0。失敗なら、エラー
//--------------------------------------------------------------------------------------------------
static int FormatDrive(int drive)
{
	char path[FS_PATH];
	FSBPB bpb;
	int result;

	PutPath(path, drive, 0, 0);
	result = fsys_ctrl((unsigned char *)path, CTRL_BPB_GET, (unsigned char *)&bpb, 0);
	if ((result != 0) && (result != FSERR_NOT_FORMAT)) {
		return (result);
	}
	result = fsys_ctrl((unsigned char *)path, CTRL_BPB_SET, (unsigned char *)&bpb, 0);
	return ((result != 0) ? result : fsys_format((unsigned char *)path, (unsigned char *)"FSYS_FORMAT_OK"));
}
//--------------------------------------------------------------------------------------------------
// DoCopy
// Desc		: 選んでいるものをコピーして、結果を出す
// Param	: 状態
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void DoCopy(FILES *f)
{
	const char *text;

	ShowGuide("コピーしています");
	switch (CopyItem(f, &f->items[f->cursor])) {
	case 0:
		text = (f->drive == DRIVE_SRAM) ? "カードにコピーしました" : "内蔵にコピーしました";
		break;
	case FSERR_EXIST:
		text = "同じ名前のものが、もうあります";
		break;
	case FSERR_DISK_FULL:
	case FSERR_DIR_FULL:
		text = "空きが足りません";
		break;
	case FSERR_NOT_FORMAT:
		text = "コピー先が初期化されていません";
		break;
	case ERROR_NESTED:
		text = "このファイルは整理できません";
		break;
	default:
		text = "コピーできませんでした";
		break;
	}
	WaitButton(text);
}
//--------------------------------------------------------------------------------------------------
// DoDelete
// Desc		: 選んでいるものを、確かめてから消す
// Param	: 状態
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void DoDelete(FILES *f)
{
	char text[FS_NAME_STR + 24];
	const FILEITEM *item;

	item = &f->items[f->cursor];
	if (item->bytes < 0) {
		WaitButton("このファイルは整理できません");
		return;
	}
	PutText(PutText(text, (const char *)item->name), " を消しますか？");
	if (!Confirm(f, text)) {
		return;
	}
	ShowGuide("消しています");
	if (DeleteItem(f->drive, item) != 0) {
		WaitButton("消せませんでした");
	}
}
//--------------------------------------------------------------------------------------------------
// DoFormat
// Desc		: 確かめてから、初期化する
// Param	: 状態
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void DoFormat(FILES *f)
{
	if (!Confirm(f, (f->drive == DRIVE_SRAM) ? "内蔵の中身が全部消えます。初期化しますか？" : "カードの中身が全部消えます。初期化しますか？")) {
		return;
	}
	ShowGuide("初期化しています");
	WaitButton((FormatDrive(f->drive) == 0) ? "初期化しました" : "初期化できませんでした");
}
//--------------------------------------------------------------------------------------------------
// DoAction
// Desc		: することを選んでもらって、する。終わったら、中身を調べ直す
// Param	: 状態
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void DoAction(FILES *f)
{
	int actions[MENU_LINES];
	int count;

	count = 0;
	if (f->count > 0) {
		actions[count++] = ACTION_COPY;
		actions[count++] = ACTION_DELETE;
	}
	if ((f->state == 0) || (f->state == FSERR_NOT_FORMAT)) {
		actions[count++] = ACTION_FORMAT;
	}
	actions[count++] = ACTION_CANCEL;

	ShowSelected(f);
	switch (SelectAction(actions, count, "I 決める II やめる")) {
	case ACTION_COPY:
		DoCopy(f);
		break;
	case ACTION_DELETE:
		DoDelete(f);
		break;
	case ACTION_FORMAT:
		DoFormat(f);
		break;
	default:
		break;
	}
	ReadDrive(f, f->drive);
	ShowAll(f);
}
//--------------------------------------------------------------------------------------------------
// filesRun
// Desc		: ファイルメンテナンスを動かす。Ⅱ か SELECT で戻る
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void filesRun(void)
{
	FILES files;
	int trigger;
	int repeat;
	int frame;
	int y;

	textClear();
	HideSprites();
	ShowGuide("調べています");
	fsys_init(files.heap, files.heap + HEAP_SIZE, 0);
	files.drive = -1;
	ReadDrive(&files, DRIVE_SRAM);
	ShowAll(&files);

	for (frame = 0; ; frame++) {
		y = SPR_HIDDEN_Y;
		if (files.count > 0) {
			y = ((LIST_ROW + ((files.cursor - files.top) * PLATE_H)) * 8) + LOCO_Y + ((frame / LOCO_STEP_FRAMES) & 1);
		}
		videoSprite(SPR_LOCO, LOCO_X, y, SPRITE_LOCO_0, SPRITE_ATTR);
		videoWaitVblank();
		padUpdate();
		trigger = padTrigger();
		repeat = padRepeat();

		if ((trigger & (PAD_2 | PAD_SELECT)) != 0) {
			break;
		}
		if ((trigger & (PAD_1 | PAD_RUN)) != 0) {
			HideSprites();
			DoAction(&files);
		}
		else if ((trigger & (PAD_LEFT | PAD_RIGHT)) != 0) {
			ReadDrive(&files, DRIVE_COUNT - 1 - files.drive);
			ShowAll(&files);
		}
		else if (((repeat & PAD_UP) != 0) && (files.cursor > 0)) {
			files.cursor--;
			ShowList(&files);
		}
		else if (((repeat & PAD_DOWN) != 0) && (files.cursor < files.count - 1)) {
			files.cursor++;
			ShowList(&files);
		}
	}
	textClear();
	HideSprites();
}
