//--------------------------------------------------------------------------------------------------
// File		: monitor.c
// Desc		: ROM のモニタ。DBPIO でホスト（huzdb、FXDB）の命令を受けて、メモリの読み書きと実行をする
//
// 書き換える変数に、初期値を付けないこと（dseg は ROM に置かれる。startup.s の説明を参照）
//
// 【手順】実機のホスト側ドライバの動きに合わせた
//   ホストは、NMI でプログラムを止める → ROM は、止まった理由を1バイト送る → ホストは命令を送る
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
//--------------------------------------------------------------------------------------------------
#include "pio.h"

#define	CTX_ADDRESS		(0x7E00)	// startup.s の CTX と合わせる
#define	CTX_SIZE		(0xA8)

#define	CMD_GO			(4)
#define	CMD_CTX_READ	(5)
#define	CMD_CTX_WRITE	(6)
#define	CMD_MEM_READ	(7)
#define	CMD_MEM_WRITE	(8)
#define	CMD_UNKNOWN41	(0x41)

int gBootMode;				// 起動の引数（0: 入口 0 またはリセット、1: 入口 1）

static void SendMemory(unsigned char *p, unsigned long size);
static void RecvMemory(unsigned char *p, unsigned long size);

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
// Param	: 止まった理由（PIO.TXT の実行ステータス。01: キーブレーク）
// Return	: なし（戻ると、startup.s が CTX のレジスタで再開する）
//--------------------------------------------------------------------------------------------------
void monitor(int reason)
{
	unsigned char *address;
	unsigned long size;
	int cmd;

	pioInit();
	pioSend(reason);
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
