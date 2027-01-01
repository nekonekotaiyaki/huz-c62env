//--------------------------------------------------------------------------------------------------
// File		: menu.c
// Desc		: BIOS の ROM のメニュー。夜空の路線図の駅が、メニューの項目
//
// 上と右で次の駅、下と左で前の駅へ、猫の手を動かす。Ⅰ か RUN で決める。
// CD プレーヤーの駅は player.c、ファイルメンテナンスの駅は files.c。ゲームの駅は、CD のタイトルを出して、決めると、ロゴ（logo.c）を流して起動する
//
// 書き換える変数に、初期値を付けないこと（dseg は ROM に置かれる。startup.s の説明を参照）
//--------------------------------------------------------------------------------------------------
#include "cd.h"
#include "disc.h"
#include "files.h"
#include "logo.h"
#include "monitor.h"
#include "pad.h"
#include "pio.h"
#include "player.h"
#include "sprite.h"
#include "text.h"
#include "video.h"

#define	IMAGE_HEADER		(16 / 2)					// 絵とパレットのヘッダー（ワード）
#define	MENU_BG_WORDS		((VIDEO_W * VIDEO_H) / 2)	// 1ワードに2ドット
#define	MENU_SPRITE_WORDS	(8192 / 2)
#define	MENU_BG_COLORS		(256)
#define	MENU_SPRITE_COLORS	(16)

// 説明の板。一番下に置く
#define	GUIDE_ROW			(26)
#define	GUIDE_W				(32)
#define	GUIDE_H				(3)
#define	GUIDE_TILE			(1)
#define	LABEL_H				(2)
#define	LABEL_TILE			(GUIDE_TILE + (GUIDE_W * GUIDE_H))
#define	LABEL_TILE_STEP		(17 * LABEL_H)	// 駅名1つに使うタイルの数の上限

// 駅。レールに沿って、手前から並べる
typedef struct {
	short		x;				// 駅の左上
	short		y;
	short		sprite;			// 駅の絵
	short		labelCol;		// 駅名の板（タイル）
	short		labelRow;
	short		labelW;
	const char	*label;
	const char	*guide;			// 選んでいるときの説明。0 なら、ディスクのタイトル
} STATION;

#define	STATION_GAME		(0)
#define	STATION_CD			(1)
#define	STATION_FILES		(2)
#define	STATION_COUNT		(3)
static const STATION sStations[STATION_COUNT] = {
	{ 118, 143, SPRITE_STATION_GAME,  8, 18,  6, "ゲーム",       0 },
	{ 172, 103, SPRITE_STATION_CD,   10, 13, 11, "ＣＤプレーヤー", "音楽ＣＤを聴きます" },
	{ 211,  59, SPRITE_STATION_FILES, 9,  8, 17, "ファイルメンテナンス", "セーブデータを整理します" }
};

// 猫の手。駅の左上からの位置と、上下の動き
#define	PAW_X				(4)
#define	PAW_Y				(33)
#define	PAW_STEP_FRAMES		(8)
#define	PAW_STEPS			(8)
static const signed char sPawMove[PAW_STEPS] = { 0, 0, 1, 2, 3, 3, 2, 1 };

// ゲームのディスクの様子
#define	DISC_FRAMES			(60)		// 調べる間隔（フレーム）
#define	DISC_UNKNOWN		(-1)		// まだ調べていない
#define	DISC_NONE			(0)			// ＣＤが入っていない
#define	DISC_NOT_GAME		(1)			// 起動できるディスクではない
#define	DISC_GAME			(2)
typedef struct {
	int			state;
	DISCINFO	info;
} GAMEDISC;

extern const unsigned short gMenuBg[];
extern const unsigned short gMenuBgClut[];
extern const unsigned short gMenuSprite[];
extern const unsigned short gMenuSpriteClut[];

static void ShowGuide(const char *text);
static void LoadImages(void);
static void ShowStationGuide(int cursor, const GAMEDISC *disc);
static void ShowMenu(int cursor, const GAMEDISC *disc);
static int CheckDisc(GAMEDISC *disc);
static void StartGame(const GAMEDISC *disc);
static void DrawSprites(int cursor, int frame);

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
// LoadImages
// Desc		: 絵とパレットを用意する
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void LoadImages(void)
{
	videoPalette(VIDEO_PAL_KING, gMenuBgClut + IMAGE_HEADER, MENU_BG_COLORS);
	videoPalette(VIDEO_PAL_SPRITE, gMenuSpriteClut + IMAGE_HEADER, MENU_SPRITE_COLORS);
	videoKram(VIDEO_KRAM_KING, 0, gMenuBg + IMAGE_HEADER, MENU_BG_WORDS);
	videoVram(VIDEO_VRAM_SPRITE, gMenuSprite + IMAGE_HEADER, MENU_SPRITE_WORDS);
	textInit();
}
//--------------------------------------------------------------------------------------------------
// ShowStationGuide
// Desc		: 選んでいる駅の説明を出す。ゲームの駅では、ディスクのタイトル
// Param	: 選んでいる駅
//			: ゲームのディスク
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowStationGuide(int cursor, const GAMEDISC *disc)
{
	if (sStations[cursor].guide != 0) {
		ShowGuide(sStations[cursor].guide);
	}
	else if (disc->state == DISC_GAME) {
		ShowGuide(disc->info.title);
	}
	else {
		ShowGuide((disc->state == DISC_NOT_GAME) ? "ゲームＣＤではありません" : "ＣＤが入っていません");
	}
}
//--------------------------------------------------------------------------------------------------
// CheckDisc
// Desc		: ディスクの様子を調べる
// Param	: ゲームのディスク
// Return	: 0 以外なら、変わった
//--------------------------------------------------------------------------------------------------
static int CheckDisc(GAMEDISC *disc)
{
	int ready;
	int old;

	old = disc->state;
	ready = cdIsReady();
	if (ready == CD_NOT_READY) {
		disc->state = DISC_NONE;
	}
	else if ((ready == CD_READY_CHANGED) || (old == DISC_NONE) || (old == DISC_UNKNOWN)) {
		disc->state = (discReadInfo(&disc->info) == 0) ? DISC_GAME : DISC_NOT_GAME;
		return (1);
	}
	return (disc->state != old);
}
//--------------------------------------------------------------------------------------------------
// StartGame
// Desc		: ディスクのプログラムを読み込んで、ロゴを流してから、始める。読めなければ戻る
// Param	: ゲームのディスク
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void StartGame(const GAMEDISC *disc)
{
	ShowGuide("読み込んでいます");
	if (discLoad(&disc->info) != 0) {
		ShowGuide("読み込めませんでした");
		return;
	}
	logoPlay();
	padExit();
	cdExit();
	videoExit();
	discRun(&disc->info);
}
//--------------------------------------------------------------------------------------------------
// ShowMenu
// Desc		: 駅名と説明を出す
// Param	: 選んでいる駅
//			: ゲームのディスク
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowMenu(int cursor, const GAMEDISC *disc)
{
	const STATION *st;
	int i;

	textClear();
	for (i = 0; i < STATION_COUNT; i++) {
		st = &sStations[i];
		textPlate(st->labelCol, st->labelRow, st->labelW, LABEL_H, LABEL_TILE + (i * LABEL_TILE_STEP), TEXT_WHITE, st->label);
	}
	ShowStationGuide(cursor, disc);
}
//--------------------------------------------------------------------------------------------------
// DrawSprites
// Desc		: 駅と猫の手を置く。選んでいる駅は、明かりをつける
// Param	: 選んでいる駅
//			: フレームの番号
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void DrawSprites(int cursor, int frame)
{
	const STATION *st;
	int pattern;
	int move;
	int i;

	st = &sStations[cursor];
	move = sPawMove[(frame / PAW_STEP_FRAMES) & (PAW_STEPS - 1)];
	videoSprite(0, st->x + PAW_X, st->y + PAW_Y + move, SPRITE_PAW, SPRITE_ATTR);
	for (i = 0; i < STATION_COUNT; i++) {
		st = &sStations[i];
		pattern = st->sprite + ((i == cursor) ? SPRITE_STATION_LIT : 0);
		videoSprite(1 + i, st->x, st->y, pattern, SPRITE_ATTR);
	}
}
//--------------------------------------------------------------------------------------------------
// romMain
// Desc		: 起動のあとの処理。メニューを動かし続ける
// Param	: 起動の引数
// Return	: なし（戻らない）
//--------------------------------------------------------------------------------------------------
void romMain(int mode)
{
	// 途中で huzdb が NMI をかければ、モニタ（monitor.c）に入るので、デバッガの ROM と同じように使える

	GAMEDISC disc;
	int cursor;
	int trigger;
	int frame;

	pioInit();
	videoInit();
	LoadImages();
	padInit();
	cdInit();

	disc.state = DISC_UNKNOWN;
	CheckDisc(&disc);
	cursor = STATION_GAME;
	frame = 0;
	ShowMenu(cursor, &disc);
	DrawSprites(cursor, frame);
	videoWaitVblank();
	videoSetDisplay(VIDEO_KING0 | VIDEO_BG | VIDEO_SPRITE);

	for (;;) {
		videoWaitVblank();
		padUpdate();
		trigger = padTrigger();
		frame++;

		if (((trigger & (PAD_UP | PAD_RIGHT)) != 0) && (cursor < STATION_COUNT - 1)) {
			cursor++;
			ShowStationGuide(cursor, &disc);
		}
		else if (((trigger & (PAD_DOWN | PAD_LEFT)) != 0) && (cursor > 0)) {
			cursor--;
			ShowStationGuide(cursor, &disc);
		}
		else if ((trigger & (PAD_1 | PAD_RUN)) != 0) {
			if (cursor == STATION_CD) {

				// ディスクの交換の知らせは、プレーヤーが受け取ってしまうので、調べ直す
				playerRun();
				disc.state = DISC_UNKNOWN;
				CheckDisc(&disc);
				ShowMenu(cursor, &disc);
			}
			else if (cursor == STATION_FILES) {
				filesRun();
				ShowMenu(cursor, &disc);
			}
			else if (disc.state == DISC_GAME) {
				StartGame(&disc);
			}
		}
		else if (((frame % DISC_FRAMES) == 0) && CheckDisc(&disc) && (cursor == STATION_GAME)) {
			ShowStationGuide(cursor, &disc);
		}
		DrawSprites(cursor, frame);
	}
}
//--------------------------------------------------------------------------------------------------
// romLeave
// Desc		: ホスト（huzdb）が、主メモリのプログラムを始める。画面とパッドを片付ける
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void romLeave(void)
{
	padExit();
	videoExit();
}
