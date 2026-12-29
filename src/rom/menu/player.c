//--------------------------------------------------------------------------------------------------
// File		: player.c
// Desc		: CD プレーヤー。曲が進むと、小さな機関車がレールを走る
//
// Ⅰ で再生と一時停止、Ⅱ で停止、左右で前と次の曲、SELECT でメニューに戻る（再生は止まる）。
// データのトラックは、一覧に出さず、飛ばす
//--------------------------------------------------------------------------------------------------
#include "player.h"
#include "cd.h"
#include "pad.h"
#include "sprite.h"
#include "text.h"
#include "video.h"

// 画面の割り付け（タイル）
#define	STATE_COL			(14)		// 再生中、停止など
#define	STATE_ROW			(8)
#define	STATE_W				(12)
#define	PLATE_H				(2)
#define	TIME_ROW			(STATE_ROW + PLATE_H)
#define	LIST_COL			(1)			// 曲の一覧
#define	LIST_ROW			(8)
#define	LIST_W				(12)
#define	LIST_LINES			(7)
#define	GUIDE_ROW			(26)
#define	GUIDE_W				(32)
#define	GUIDE_H				(3)

// 使うタイル
#define	GUIDE_TILE			(1)
#define	STATE_TILE			(GUIDE_TILE + (GUIDE_W * GUIDE_H))
#define	TIME_TILE			(STATE_TILE + (STATE_W * PLATE_H))
#define	LIST_TILE			(TIME_TILE + (STATE_W * PLATE_H))
#define	LIST_LINE_TILES		(LIST_W * PLATE_H)

#define	STATUS_FRAMES		(6)			// 再生の状態を調べる間隔（画面のフレーム数）
#define	READY_FRAMES		(60)		// ディスクが入ったかを調べる間隔
#define	STATUS_ERROR_MAX	(5)			// 続けて失敗したら、ディスクがなくなったとみなす

// スプライトの番号と、煙
#define	SPR_LOCO			(0)
#define	SPR_SMOKE			(1)
#define	SMOKE_COUNT			(3)
#define	SMOKE_LIFE			(12)		// 煙1つの寿命（SMOKE_STEP_FRAMES 単位）
#define	SMOKE_STEP_FRAMES	(4)
#define	SPR_HIDDEN_Y		(VIDEO_H)	// 画面の外

// レールの上の機関車の位置（左上）と向き。始めから終わりまで、同じ間隔で並ぶ
#define	RAIL_STEPS			(32)
#define	RAIL_SCALE			(16)		// 点と点の間を、さらに分ける数
typedef struct {
	short	x;
	short	y;
	short	angle;
} RAILPOINT;
static const RAILPOINT sRail[RAIL_STEPS + 1] = {
	{ 66, 172, 0 }, { 73, 169, 0 }, { 80, 166, 0 }, { 87, 163, 0 },
	{ 94, 161, 0 }, { 101, 158, 0 }, { 109, 156, 0 }, { 116, 152, 0 },
	{ 122, 149, 0 }, { 129, 145, 0 }, { 136, 142, 0 }, { 141, 139, 1 },
	{ 148, 134, 1 }, { 154, 130, 1 }, { 160, 125, 1 }, { 166, 121, 1 },
	{ 172, 116, 1 }, { 177, 112, 2 }, { 182, 106, 2 }, { 188, 101, 2 },
	{ 193, 95, 2 }, { 198, 89, 2 }, { 203, 84, 2 }, { 207, 77, 2 },
	{ 211, 72, 3 }, { 214, 66, 3 }, { 218, 59, 3 }, { 221, 52, 3 },
	{ 223, 44, 3 }, { 224, 39, 4 }, { 225, 31, 4 }, { 224, 27, 5 },
	{ 221, 19, 5 }
};

#define	LOCO_ANGLES			(6)
static const short sLoco[LOCO_ANGLES] = {
	SPRITE_LOCO_0, SPRITE_LOCO_1, SPRITE_LOCO_2, SPRITE_LOCO_3, SPRITE_LOCO_4, SPRITE_LOCO_5
};

// 一番下の板の説明
#define	GUIDE_NONE			(-1)
#define	GUIDE_CONTROL		(0)
#define	GUIDE_NO_DISC		(1)
#define	GUIDE_NO_AUDIO		(2)
static const char *const sGuides[] = {
	"I 再生・一時停止 II 停止 ←→ 曲 SEL 戻る",
	"ＣＤが入っていません　　SEL 戻る",
	"音楽の入っていないＣＤです　　SEL 戻る"
};

// プレーヤーの状態。スタックに置く
typedef struct {
	CDTOC		toc;
	CDSTATUS	status;
	int			hasDisc;		// 0 以外なら、音楽の曲があるディスクが入っている
	int			track;			// 今の曲
	int			last;			// 頼んである再生の、最後の曲
	int			isPlaying;		// 0 以外なら、再生を続けるつもり（一時停止も含む）
	int			errors;			// 続けて失敗した回数
	int			guide;			// 出している説明（GUIDE_*）
	int			shownTrack;		// 画面に出ている曲、状態、秒。-1 なら、まだ出していない
	int			shownState;
	long		shownSecond;
} PLAYER;

static void ShowGuide(PLAYER *p, int guide);
static char *PutNumber(char *p, int value, int digits, int pad);
static char *PutTime(char *p, long frames);
static int FindAudio(const CDTOC *toc, int track, int step);
static void Play(PLAYER *p, int track);
static void OpenDisc(PLAYER *p);
static void CloseDisc(PLAYER *p);
static void ShowList(const PLAYER *p);
static void ShowState(PLAYER *p);
static void HandlePad(PLAYER *p, int trigger);
static void UpdateStatus(PLAYER *p);
static void DrawLoco(const PLAYER *p, int frame);
static void HideSprites(void);

//--------------------------------------------------------------------------------------------------
// ShowGuide
// Desc		: 一番下の板に、説明を出す。もう出ていれば、何もしない
// Param	: プレーヤー
//			: 説明（GUIDE_*）
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowGuide(PLAYER *p, int guide)
{
	if (guide != p->guide) {
		p->guide = guide;
		textPlate(0, GUIDE_ROW, GUIDE_W, GUIDE_H, GUIDE_TILE, TEXT_WHITE, sGuides[guide]);
	}
}
//--------------------------------------------------------------------------------------------------
// PutNumber
// Desc		: 数を、決まった桁数の文字にする
// Param	: 書く先
//			: 数
//			: 桁数（3 まで）
//			: 上の桁の 0 の代わりに置く文字
// Return	: 次に書く位置
//--------------------------------------------------------------------------------------------------
static char *PutNumber(char *p, int value, int digits, int pad)
{
	int i;

	for (i = digits - 1; i >= 0; i--) {
		p[i] = (char)(((value == 0) && (i < digits - 1)) ? pad : ('0' + (value % 10)));
		value /= 10;
	}
	return (p + digits);
}
//--------------------------------------------------------------------------------------------------
// PutTime
// Desc		: 時間を「分:秒」の文字にする
// Param	: 書く先
//			: フレーム数
// Return	: 次に書く位置
//--------------------------------------------------------------------------------------------------
static char *PutTime(char *p, long frames)
{
	int second;

	second = (int)(frames / CD_FRAMES);
	p = PutNumber(p, second / 60, 2, ' ');
	*p++ = ':';
	return (PutNumber(p, second % 60, 2, '0'));
}
//--------------------------------------------------------------------------------------------------
// FindAudio
// Desc		: 音楽の曲を探す
// Param	: 曲の一覧
//			: 探し始める番号
//			: 進む向き（1 か -1）
// Return	: 番号。なければ 0
//--------------------------------------------------------------------------------------------------
static int FindAudio(const CDTOC *toc, int track, int step)
{
	while ((track >= toc->first) && (track <= toc->last)) {
		if (toc->isAudio[track]) {
			return (track);
		}
		track += step;
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// Play
// Desc		: 曲を再生する。データのトラックの手前まで、続けて再生する
// Param	: プレーヤー
//			: 曲
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void Play(PLAYER *p, int track)
{
	p->track = track;
	p->last = track;
	while ((p->last < p->toc.last) && p->toc.isAudio[p->last + 1]) {
		p->last++;
	}
	p->isPlaying = (cdPlay(track, p->last) == 0);
	p->status.state = p->isPlaying ? CD_PLAY : CD_STOP;
	p->status.track = track;
	p->status.frames = 0;
}
//--------------------------------------------------------------------------------------------------
// OpenDisc
// Desc		: ディスクを調べる。音楽の曲があれば、一覧を出す。再生は始めない
// Param	: プレーヤー
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void OpenDisc(PLAYER *p)
{
	if ((cdIsReady() == CD_NOT_READY) || (cdReadToc(&p->toc) != 0)) {
		ShowGuide(p, GUIDE_NO_DISC);
		return;
	}
	p->track = FindAudio(&p->toc, p->toc.first, 1);
	if (p->track == 0) {
		ShowGuide(p, GUIDE_NO_AUDIO);
		return;
	}
	p->hasDisc = 1;
	p->isPlaying = 0;
	p->errors = 0;
	p->status.state = CD_STOP;
	p->status.track = p->track;
	p->status.frames = 0;
	p->shownTrack = -1;
	p->shownState = -1;
	p->shownSecond = -1;
	ShowGuide(p, GUIDE_CONTROL);
}
//--------------------------------------------------------------------------------------------------
// CloseDisc
// Desc		: ディスクがなくなったときの画面にする
// Param	: プレーヤー
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void CloseDisc(PLAYER *p)
{
	p->hasDisc = 0;
	textClear();
	HideSprites();
	p->guide = GUIDE_NONE;
	ShowGuide(p, GUIDE_NO_DISC);
}
//--------------------------------------------------------------------------------------------------
// ShowList
// Desc		: 曲の一覧を出す。今の曲は黄色。入りきらなければ、今の曲が真ん中に来るようにずらす
// Param	: プレーヤー
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowList(const PLAYER *p)
{
	char text[16];
	char *s;
	int track;
	int next;
	int line;
	int color;

	// 一番上に出す曲。今の曲から、半分だけ戻る
	track = p->track;
	for (line = 0; line < LIST_LINES / 2; line++) {
		next = FindAudio(&p->toc, track - 1, -1);
		if (next == 0) {
			break;
		}
		track = next;
	}

	// 下が余るなら、その分も戻る
	next = track;
	for (line = 1; line < LIST_LINES; line++) {
		next = FindAudio(&p->toc, next + 1, 1);
		if (next == 0) {
			break;
		}
	}
	for (; line < LIST_LINES; line++) {
		next = FindAudio(&p->toc, track - 1, -1);
		if (next == 0) {
			break;
		}
		track = next;
	}

	for (line = 0; (line < LIST_LINES) && (track != 0); line++) {
		s = PutNumber(text, track, 2, ' ');
		*s++ = ' ';
		*s++ = ' ';
		s = PutTime(s, p->toc.start[track + 1] - p->toc.start[track]);
		*s = 0;
		color = (track == p->track) ? TEXT_YELLOW : TEXT_WHITE;
		textPlate(LIST_COL, LIST_ROW + (line * PLATE_H), LIST_W, PLATE_H,
			LIST_TILE + (line * LIST_LINE_TILES), color, text);
		track = FindAudio(&p->toc, track + 1, 1);
	}
}
//--------------------------------------------------------------------------------------------------
// ShowState
// Desc		: 状態、曲の番号、経過時間、一覧のうち、変わったものだけ出し直す
// Param	: プレーヤー
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void ShowState(PLAYER *p)
{
	char text[16];
	char *s;
	long second;
	int isNewTrack;

	isNewTrack = (p->track != p->shownTrack);
	if (isNewTrack) {
		p->shownTrack = p->track;
		ShowList(p);
	}
	if (p->status.state != p->shownState) {
		p->shownState = p->status.state;
		textPlate(STATE_COL, STATE_ROW, STATE_W, PLATE_H, STATE_TILE, TEXT_WHITE,
			(p->shownState == CD_PLAY) ? "再生中" : ((p->shownState == CD_PAUSE) ? "一時停止" : "停止"));
	}
	second = p->status.frames / CD_FRAMES;
	if (isNewTrack || (second != p->shownSecond)) {
		p->shownSecond = second;
		s = PutNumber(text, p->track, 2, ' ');
		*s++ = ' ';
		*s++ = ' ';
		s = PutTime(s, p->status.frames);
		*s = 0;
		textPlate(STATE_COL, TIME_ROW, STATE_W, PLATE_H, TIME_TILE, TEXT_YELLOW, text);
	}
}
//--------------------------------------------------------------------------------------------------
// HandlePad
// Desc		: パッドの操作
// Param	: プレーヤー
//			: 新しく押されたボタン
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void HandlePad(PLAYER *p, int trigger)
{
	int track;

	if ((trigger & (PAD_1 | PAD_RUN)) != 0) {
		if (!p->isPlaying) {
			Play(p, p->track);
		}
		else if (cdPause(p->status.state == CD_PLAY) == 0) {
			p->status.state = (p->status.state == CD_PLAY) ? CD_PAUSE : CD_PLAY;
		}
	}
	else if ((trigger & PAD_2) != 0) {
		cdStop();
		p->isPlaying = 0;
		p->status.state = CD_STOP;
		p->status.frames = 0;
	}
	else if ((trigger & (PAD_LEFT | PAD_RIGHT)) != 0) {
		track = ((trigger & PAD_RIGHT) != 0) ? FindAudio(&p->toc, p->track + 1, 1) : FindAudio(&p->toc, p->track - 1, -1);
		if (track != 0) {
			if (p->isPlaying) {
				Play(p, track);
			}
			else {
				p->track = track;
			}
		}
	}
}
//--------------------------------------------------------------------------------------------------
// UpdateStatus
// Desc		: ドライブの状態を調べる。再生が終わっていたら、次の曲へ進む
// Param	: プレーヤー
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void UpdateStatus(PLAYER *p)
{
	CDSTATUS status;
	int track;

	if (cdStatus(&status) != 0) {
		p->errors++;
		if (p->errors >= STATUS_ERROR_MAX) {
			CloseDisc(p);
		}
		return;
	}
	p->errors = 0;
	if (!p->isPlaying) {
		return;
	}

	if (status.state != CD_STOP) {

		// 曲の終わりの空きでは、次のトラックの番号が返る。それがデータなら、今の曲のままにする
		p->status.state = status.state;
		if ((status.track >= p->toc.first) && (status.track <= p->toc.last) && p->toc.isAudio[status.track]) {
			p->track = status.track;
			p->status.track = status.track;
			p->status.frames = status.frames;
		}
		return;
	}

	// 頼んだところまで終わった。データのトラックの先に曲があれば続け、なければ最初の曲で止まる
	track = FindAudio(&p->toc, p->last + 1, 1);
	if (track != 0) {
		Play(p, track);
		return;
	}
	p->isPlaying = 0;
	p->track = FindAudio(&p->toc, p->toc.first, 1);
	p->status.state = CD_STOP;
	p->status.frames = 0;
}
//--------------------------------------------------------------------------------------------------
// DrawLoco
// Desc		: 機関車を、曲の進み具合に合わせた位置に置く。再生中は、煙を出す
// Param	: プレーヤー
//			: 画面のフレームの番号
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void DrawLoco(const PLAYER *p, int frame)
{
	const RAILPOINT *a;
	const RAILPOINT *b;
	long length;
	long pos;
	int step;
	int rest;
	int age;
	int x;
	int y;
	int i;

	length = p->toc.start[p->track + 1] - p->toc.start[p->track];
	pos = (length > 0) ? ((p->status.frames * (RAIL_STEPS * RAIL_SCALE)) / length) : 0;
	pos = (pos >= RAIL_STEPS * RAIL_SCALE) ? ((RAIL_STEPS * RAIL_SCALE) - 1) : pos;
	step = (int)pos / RAIL_SCALE;
	rest = (int)pos % RAIL_SCALE;

	a = &sRail[step];
	b = &sRail[step + 1];
	x = a->x + (((b->x - a->x) * rest) / RAIL_SCALE);
	y = a->y + (((b->y - a->y) * rest) / RAIL_SCALE);
	videoSprite(SPR_LOCO, x, y, sLoco[a->angle], SPRITE_ATTR);

	// 煙。機関車の上から、左上へ流れて消える
	frame /= SMOKE_STEP_FRAMES;
	for (i = 0; i < SMOKE_COUNT; i++) {
		age = (frame + (i * (SMOKE_LIFE / SMOKE_COUNT))) % SMOKE_LIFE;
		videoSprite(SPR_SMOKE + i, x - age, (p->status.state == CD_PLAY) ? (y - 10 - age) : SPR_HIDDEN_Y,
			(age < SMOKE_LIFE / 2) ? SPRITE_SMOKE_0 : SPRITE_SMOKE_1, SPRITE_ATTR);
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

	for (i = 0; i < SPR_SMOKE + SMOKE_COUNT; i++) {
		videoSprite(i, 0, SPR_HIDDEN_Y, 0, SPRITE_ATTR);
	}
}
//--------------------------------------------------------------------------------------------------
// playerRun
// Desc		: CD プレーヤーを動かす。SELECT で戻る
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void playerRun(void)
{
	PLAYER player;
	int trigger;
	int frame;

	player.hasDisc = 0;
	player.isPlaying = 0;
	player.guide = GUIDE_NONE;
	textClear();
	HideSprites();
	OpenDisc(&player);

	for (frame = 1; ; frame++) {
		videoWaitVblank();
		padUpdate();
		trigger = padTrigger();
		if ((trigger & PAD_SELECT) != 0) {
			break;
		}

		if (!player.hasDisc) {
			if ((frame % READY_FRAMES) == 0) {
				OpenDisc(&player);
			}
			continue;
		}
		HandlePad(&player, trigger);
		if ((frame % STATUS_FRAMES) == 0) {
			UpdateStatus(&player);
		}
		if (player.hasDisc) {
			ShowState(&player);
			DrawLoco(&player, frame);
		}
	}

	if (player.isPlaying) {
		cdStop();
	}
	textClear();
	HideSprites();
}
