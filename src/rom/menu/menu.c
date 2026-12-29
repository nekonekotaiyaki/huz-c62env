//--------------------------------------------------------------------------------------------------
// File		: menu.c
// Desc		: BIOS の ROM のメニュー。夜空の路線図の駅が、メニューの項目
//
// 上と右で次の駅、下と左で前の駅へ、猫の手を動かす。Ⅰ か RUN で決める。
// CD プレーヤーの駅は player.c。ゲームの駅は、まだない
//
// 書き換える変数に、初期値を付けないこと（dseg は ROM に置かれる。startup.s の説明を参照）
//--------------------------------------------------------------------------------------------------
#include "cd.h"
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
#define	LABEL_TILE_STEP		(16 * LABEL_H)	// 駅名1つに使うタイルの数の上限

// 駅。レールに沿って、手前から並べる
typedef struct {
	short		x;				// 駅の左上
	short		y;
	short		sprite;			// 駅の絵
	short		labelCol;		// 駅名の板（タイル）
	short		labelRow;
	short		labelW;
	const char	*label;
	const char	*guide;			// 選んでいるときの説明
} STATION;

#define	STATION_GAME		(0)
#define	STATION_CD			(1)
#define	STATION_COUNT		(2)
static const STATION sStations[STATION_COUNT] = {
	{ 118, 143, SPRITE_STATION_GAME,  8, 18,  6, "ゲーム",       "ＣＤ－ＲＯＭのゲームで遊びます" },
	{ 172, 103, SPRITE_STATION_CD,   10, 13, 11, "ＣＤプレーヤー", "音楽ＣＤを聴きます" }
};

// 猫の手。駅の左上からの位置と、上下の動き
#define	PAW_X				(4)
#define	PAW_Y				(33)
#define	PAW_STEP_FRAMES		(8)
#define	PAW_STEPS			(8)
static const signed char sPawMove[PAW_STEPS] = { 0, 0, 1, 2, 3, 3, 2, 1 };

extern const unsigned short gMenuBg[];
extern const unsigned short gMenuBgClut[];
extern const unsigned short gMenuSprite[];
extern const unsigned short gMenuSpriteClut[];

static void ShowGuide(const char *text);
static void LoadImages(void);
static void ShowMenu(int cursor);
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
	videoKing(gMenuBg + IMAGE_HEADER, MENU_BG_WORDS);
	videoVram(VIDEO_VRAM_SPRITE, gMenuSprite + IMAGE_HEADER, MENU_SPRITE_WORDS);
	textInit();
}
//--------------------------------------------------------------------------------------------------
// ShowMenu
// Desc		: 駅名と説明を出す
// Param	: 選んでいる駅
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowMenu(int cursor)
{
	const STATION *st;
	int i;

	textClear();
	for (i = 0; i < STATION_COUNT; i++) {
		st = &sStations[i];
		textPlate(st->labelCol, st->labelRow, st->labelW, LABEL_H, LABEL_TILE + (i * LABEL_TILE_STEP), TEXT_WHITE, st->label);
	}
	ShowGuide(sStations[cursor].guide);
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

	int cursor;
	int trigger;
	int frame;

	pioInit();
	videoInit();
	LoadImages();
	padInit();
	cdInit();

	cursor = 0;
	frame = 0;
	ShowMenu(cursor);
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
			ShowGuide(sStations[cursor].guide);
		}
		else if (((trigger & (PAD_DOWN | PAD_LEFT)) != 0) && (cursor > 0)) {
			cursor--;
			ShowGuide(sStations[cursor].guide);
		}
		else if ((trigger & (PAD_1 | PAD_RUN)) != 0) {
			if (cursor == STATION_CD) {
				playerRun();
				ShowMenu(cursor);
			}
			else {
				ShowGuide("この駅は、まだ工事中です");
			}
		}
		DrawSprites(cursor, frame);
	}
}
