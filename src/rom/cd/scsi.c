//--------------------------------------------------------------------------------------------------
// File		: scsi.c
// Desc		: SCSI のコマンドの送受信（HuC6272）
//
// 割り込みは使わない。コマンドとステータスは、1バイトずつ REQ と ACK で受け渡す。
// データの受け取りは、レジスタを読むだけで ACK が返る擬似 DMA を使う（主メモリに直接入れる DMA はない）
//--------------------------------------------------------------------------------------------------
#include "scsi.h"
#include "io.h"

// HuC6272 のレジスタ
#define	SCSI_DATA			(0x00)
#define	SCSI_ICMD			(0x01)
#define	SCSI_MODE			(0x02)
#define	SCSI_TCMD			(0x03)
#define	SCSI_CBSTAT			(0x04)
#define	SCSI_BUSSTAT		(0x05)		// 上位16ビットは、擬似 DMA のデータ
#define	SCSI_DMARCV			(0x07)
#define	SCSI_DMACR			(0x0B)

#define	MODE_DMA			(0x02)
#define	BUSSTAT_DMAREQ		(0x40)		// 擬似 DMA のデータがある
#define	BUSSTAT_PHASE		(0x08)		// フェーズが TCMD と同じ
#define	ICMD_RST			(0x80)
#define	ICMD_ACK			(0x10)
#define	ICMD_SEL			(0x04)
#define	ICMD_DBUS			(0x01)		// データバスに出力する

#define	CBSTAT_BSY			(0x40)
#define	CBSTAT_REQ			(0x20)
#define	CBSTAT_PHASE(value)	(((value) >> 2) & 7)	// MSG、C/D、I/O。TCMD と同じ並び

// フェーズ
#define	PHASE_IN			(0x01)		// 相手から受け取る向き
#define	PHASE_DATA_IN		(0x01)
#define	PHASE_COMMAND		(0x02)
#define	PHASE_STATUS		(0x03)

// 待つ回数。正確な時間ではなく、止まらないための上限
// CAUTION: 1回あたりの時間は、I/O のウェイトによる。ほかは数秒より長いつもりの値。
// 選択は、4ミリ秒くらい。SCSI の決まりのおすすめ（0.25 秒）より、ずっと短い。ドライブがないときも、メニューは
// 1秒ごとに調べるので、長く待つと、その間のボタンを取りこぼす
#define	WAIT_SELECT			(5000)
#define	WAIT_REQ			(4000000)
#define	WAIT_RESET			(200000)

static int Read(int no);
static void Write(int no, int data);
static int Wait(int mask, int value, long count);
static void Abort(void);
static long Receive(unsigned char *data, long size);

//--------------------------------------------------------------------------------------------------
// Read
// Desc		: レジスタを読む
// Param	: 番号
// Return	: 値
//--------------------------------------------------------------------------------------------------
static int Read(int no)
{
	KING_AR = no;
	return (KING_DRL & 0xFF);
}
//--------------------------------------------------------------------------------------------------
// Write
// Desc		: レジスタに書く
// Param	: 番号
//			: 値
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void Write(int no, int data)
{
	KING_AR = no;
	KING_DRL = data;
}
//--------------------------------------------------------------------------------------------------
// Wait
// Desc		: バスの信号が、決まった値になるまで待つ
// Param	: 見る信号（CBSTAT_*）
//			: 待つ値
//			: 待つ回数の上限
// Return	: 0=なった、SCSI_ERROR=ならなかった
//--------------------------------------------------------------------------------------------------
static int Wait(int mask, int value, long count)
{
	KING_AR = SCSI_CBSTAT;
	while (count > 0) {
		if ((KING_DRL & mask) == value) {
			return (0);
		}
		count--;
	}
	return (SCSI_ERROR);
}
//--------------------------------------------------------------------------------------------------
// Abort
// Desc		: バスリセットをかけて、バスを空ける
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void Abort(void)
{
	int i;

	// CAUTION: リセットの長さは、SCSI の決まり（25マイクロ秒以上）より十分長いつもりの値

	Write(SCSI_ICMD, ICMD_RST);
	for (i = 0; i < 1000; i++) {
		(void)Read(SCSI_ICMD);
	}
	Write(SCSI_ICMD, 0);
	Wait(CBSTAT_BSY, 0, WAIT_RESET);
}
//--------------------------------------------------------------------------------------------------
// Receive
// Desc		: データを、擬似 DMA で受け取る。TCMD は、先に合わせておくこと
// Param	: 受け取る先
//			: 受け取る大きさの上限
// Return	: 受け取った大きさ
//--------------------------------------------------------------------------------------------------
static long Receive(unsigned char *data, long size)
{
	unsigned char *p;
	unsigned long value;
	long wait;

	Write(SCSI_MODE, MODE_DMA);
	Write(SCSI_DMARCV, 0);
	KING_AR = SCSI_BUSSTAT;

	p = data;
	wait = WAIT_REQ;
	while (size > 0) {
		value = KING_DR;
		if ((value & BUSSTAT_DMAREQ) != 0) {
			*p = (unsigned char)(value >> 16);
			p++;
			size--;
			wait = WAIT_REQ;
		}
		else {
			wait--;
			if (((value & BUSSTAT_PHASE) == 0) || (wait == 0)) {
				break;
			}
		}
	}
	Write(SCSI_MODE, 0);
	return (p - data);
}
//--------------------------------------------------------------------------------------------------
// scsiInit
// Desc		: SCSI を使えるようにする。前のプログラムが途中で止まっていたら、バスをリセットする
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void scsiInit(void)
{
	Write(SCSI_ICMD, 0);
	Write(SCSI_MODE, 0);
	Write(SCSI_TCMD, 0);
	Write(SCSI_DMACR, 0);
	if ((Read(SCSI_CBSTAT) & CBSTAT_BSY) != 0) {
		Abort();
	}
}
//--------------------------------------------------------------------------------------------------
// scsiCommand
// Desc		: コマンドを送り、データを受け取って、終わるまで待つ
// Param	: 相手の ID
//			: コマンド。長さは相手が決めるので、12バイトぶん用意しておく
//			: 受け取る先。いらなければ 0
//			: 受け取る大きさの上限。超えた分は捨てる
// Return	: ステータス（SCSI_GOOD など）。SCSI_ERROR=応答がない
//--------------------------------------------------------------------------------------------------
int scsiCommand(int id, const unsigned char *cdb, unsigned char *data, long size)
{
	int status;
	int phase;
	int value;
	int icmd;
	long received;

	if (Wait(CBSTAT_BSY, 0, WAIT_RESET) != 0) {
		Abort();
	}

	// 相手を選ぶ
	Write(SCSI_DATA, 1 << id);
	Write(SCSI_ICMD, ICMD_DBUS | ICMD_SEL);
	value = Wait(CBSTAT_BSY, CBSTAT_BSY, WAIT_SELECT);
	Write(SCSI_ICMD, 0);
	if (value != 0) {
		return (SCSI_ERROR);
	}

	// 相手が決めるフェーズに合わせて、1バイトずつ受け渡す。バスが空いたら終わり
	status = SCSI_ERROR;
	for (;;) {
		KING_AR = SCSI_CBSTAT;
		for (phase = WAIT_REQ; phase > 0; phase--) {
			value = KING_DRL;
			if (((value & CBSTAT_REQ) != 0) || ((value & CBSTAT_BSY) == 0)) {
				break;
			}
		}
		if (phase == 0) {
			Abort();
			return (SCSI_ERROR);
		}
		if ((value & CBSTAT_BSY) == 0) {
			return (status);
		}
		phase = CBSTAT_PHASE(value);
		Write(SCSI_TCMD, phase);

		// 決めた大きさまでは、まとめて受け取る。そのあとのデータは、下で1バイトずつ捨てる
		if ((phase == PHASE_DATA_IN) && (size > 0)) {
			received = Receive(data, size);
			data += received;
			size -= received;
			continue;
		}

		icmd = 0;
		if ((phase & PHASE_IN) != 0) {
			value = Read(SCSI_DATA);
			if (phase == PHASE_STATUS) {
				status = value;
			}
		}
		else {
			icmd = ICMD_DBUS;
			value = 0;
			if (phase == PHASE_COMMAND) {
				value = *cdb;
				cdb++;
			}
			Write(SCSI_DATA, value);
			Write(SCSI_ICMD, icmd);
		}
		Write(SCSI_ICMD, icmd | ICMD_ACK);
		value = Wait(CBSTAT_REQ, 0, WAIT_REQ);
		Write(SCSI_ICMD, 0);
		if (value != 0) {
			Abort();
			return (SCSI_ERROR);
		}
	}
}
