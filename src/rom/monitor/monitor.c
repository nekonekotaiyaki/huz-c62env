//--------------------------------------------------------------------------------------------------
// File		: monitor.c
// Desc		: ROM のモニタ。DBPIO でホスト（huzdb、FXDB）の命令を受けて、メモリの読み書きと実行をする
//
// 書き換える変数に、初期値を付けないこと（dseg は ROM に置かれる。startup.s の説明を参照）
//
// 【手順】実機のホスト側ドライバの動きに合わせた
//   ホストは、NMI でプログラムを止める → ROM は、止まった理由を1バイト送る → ホストは命令を送る
//   例外（trap など）では、プログラムが自分で止まる。そのあとは同じ
//   命令は 0x48 0x75（"Hu"）、番号の3バイト。数値は4バイトで、下位が先
//     4     再開（CTX のレジスタで動かす。応答なし）
//     5     CTX の 0xA8 バイトを、ホストへ送る
//     6     ホストから 0xA8 バイトを受けて、CTX に置く
//     7     アドレス、長さを受けて、主メモリをホストへ送る
//     8     アドレス、長さを受けて、ホストから来るデータを主メモリに置く
//     0x41  ドライバが、実行の前に送る。データも応答もない。意味が分からないので、何もしない
// 【CAUTION】
//   - 上のほかの命令（9、0x0A と、デバイスの RAM の読み書き）は、まだない。来たら無視するので、データが続く命令では、
//     その後の通信がずれる
//   - 読み書きは、1バイトずつ行う
//   - trap $1F の理由が 07 なのは、FXDB が $1F をブレークポイントに使って、07 を待つことから。trap $10〜$17 が
//     0x12〜0x19 なのも、FXDB の表示から。trap $18〜$1E は、分からないので 07 にした
//--------------------------------------------------------------------------------------------------
#include "pio.h"

#define	CTX_ADDRESS		(0x7E00)	// startup.s の CTX と合わせる
#define	CTX_SIZE		(0xA8)

// 例外コード（ecr の下位16ビット。V810 ユーザーズ・マニュアル 表6-1）
#define	EXC_FLOAT_RESERVED	(0xFF60)
#define	EXC_FLOAT_OVERFLOW	(0xFF64)
#define	EXC_FLOAT_ZERODIV	(0xFF68)
#define	EXC_FLOAT_INVALID	(0xFF70)
#define	EXC_ZERODIV			(0xFF80)
#define	EXC_OPCODE			(0xFF90)
#define	EXC_TRAP0			(0xFFA0)	// trap $00〜$0F
#define	EXC_TRAP1			(0xFFB0)	// trap $10〜$1F
#define	EXC_ADTRAP			(0xFFC0)

// 止まった理由（PIO.TXT の実行ステータス）
#define	STATUS_KEYBREAK			(0x01)
#define	STATUS_ADTRAP			(0x05)
#define	STATUS_TRAP				(0x06)
#define	STATUS_SOFTBREAK		(0x07)
#define	STATUS_OPCODE			(0x08)
#define	STATUS_ZERODIV			(0x09)
#define	STATUS_FLOAT_INVALID	(0x0A)
#define	STATUS_FLOAT_ZERODIV	(0x0B)
#define	STATUS_FLOAT_OVERFLOW	(0x0C)
#define	STATUS_FLOAT_RESERVED	(0x0F)
#define	STATUS_BRK0				(0x12)		// trap $10。$17 まで続く
#define	BRK_COUNT				(8)

#define	CMD_GO			(4)
#define	CMD_CTX_READ	(5)
#define	CMD_CTX_WRITE	(6)
#define	CMD_MEM_READ	(7)
#define	CMD_MEM_WRITE	(8)
#define	CMD_UNKNOWN41	(0x41)

int gBootMode;				// 起動の引数（0: 入口 0 またはリセット、1: 入口 1）

static int ExceptionStatus(unsigned long code);
static void SendMemory(unsigned char *p, unsigned long size);
static void RecvMemory(unsigned char *p, unsigned long size);

//--------------------------------------------------------------------------------------------------
// ExceptionStatus
// Desc		: 例外コードを、止まった理由に直す
// Param	: 例外コード
// Return	: 止まった理由（PIO.TXT の実行ステータス）
//--------------------------------------------------------------------------------------------------
static int ExceptionStatus(unsigned long code)
{
	if ((code >= EXC_TRAP1) && (code < EXC_TRAP1 + BRK_COUNT)) {
		return (STATUS_BRK0 + (int)(code - EXC_TRAP1));
	}
	if ((code >= EXC_TRAP0) && (code < EXC_TRAP1)) {
		return (STATUS_TRAP);
	}
	switch (code) {
	case EXC_FLOAT_RESERVED:	return (STATUS_FLOAT_RESERVED);
	case EXC_FLOAT_OVERFLOW:	return (STATUS_FLOAT_OVERFLOW);
	case EXC_FLOAT_ZERODIV:		return (STATUS_FLOAT_ZERODIV);
	case EXC_FLOAT_INVALID:		return (STATUS_FLOAT_INVALID);
	case EXC_ZERODIV:			return (STATUS_ZERODIV);
	case EXC_OPCODE:			return (STATUS_OPCODE);
	case EXC_ADTRAP:			return (STATUS_ADTRAP);
	}
	return (STATUS_SOFTBREAK);
}
//--------------------------------------------------------------------------------------------------
// SendMemory
// Desc		: 主メモリを、ホストへ送る
// Param	: アドレス
//			: 長さ（バイト）
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void SendMemory(unsigned char *p, unsigned long size)
{
	while (size != 0) {
		pioSend(*p);
		p++;
		size--;
	}
}
//--------------------------------------------------------------------------------------------------
// RecvMemory
// Desc		: ホストから来るデータを、主メモリに置く
// Param	: アドレス
//			: 長さ（バイト）
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void RecvMemory(unsigned char *p, unsigned long size)
{
	while (size != 0) {
		*p = pioRecv();
		p++;
		size--;
	}
}
//--------------------------------------------------------------------------------------------------
// romMain
// Desc		: 起動のあとの処理。戻ると、startup.s が NMI を待つ
// Param	: 起動の引数
// Return	: なし
//--------------------------------------------------------------------------------------------------
void romMain(int mode)
{
	gBootMode = mode;
	pioInit();
}
//--------------------------------------------------------------------------------------------------
// monitor
// Desc		: プログラムが止まったときに呼ばれる。再開の命令が来るまで、ホストの命令を処理する
// Param	: 例外で止まったなら 0 以外、NMI（キーブレーク）なら 0
//			: ecr の値。下位16ビットが、例外コード
// Return	: なし（戻ると、startup.s が CTX のレジスタで再開する）
//--------------------------------------------------------------------------------------------------
void monitor(int isException, unsigned long ecr)
{
	unsigned char *address;
	unsigned long size;
	int cmd;

	pioInit();
	pioSend(isException ? ExceptionStatus(ecr & 0xFFFF) : STATUS_KEYBREAK);
	for (;;) {
		if (pioRecv() != 0x48) {
			continue;
		}
		if (pioRecv() != 0x75) {
			continue;
		}
		cmd = pioRecv();
		switch (cmd) {
		case CMD_GO:
			return;
		case CMD_CTX_READ:
			SendMemory((unsigned char *)CTX_ADDRESS, CTX_SIZE);
			break;
		case CMD_CTX_WRITE:
			RecvMemory((unsigned char *)CTX_ADDRESS, CTX_SIZE);
			break;
		case CMD_MEM_READ:
			address = (unsigned char *)pioRecvWord();
			size = pioRecvWord();
			SendMemory(address, size);
			break;
		case CMD_MEM_WRITE:
			address = (unsigned char *)pioRecvWord();
			size = pioRecvWord();
			RecvMemory(address, size);
			break;
		case CMD_UNKNOWN41:
		default:
			break;
		}
	}
}
