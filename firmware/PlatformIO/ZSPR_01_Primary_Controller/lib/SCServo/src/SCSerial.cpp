/*
 * SCSerial.h
 * FIT serial servo hardware interface layer program
 */

#include "SCSerial.h"

SCSerial::SCSerial()
{
	IOTimeOut = 100;
	pSerial = NULL;
	Err = 0;
}

SCSerial::SCSerial(u8 End):SCS(End)
{
	IOTimeOut = 100;
	pSerial = NULL;
	Err = 0;
}

SCSerial::SCSerial(u8 End, u8 Level):SCS(End, Level)
{
	IOTimeOut = 100;
	pSerial = NULL;
	Err = 0;
}

// Blocks in the UART driver (HardwareSerial::readBytes -> uart_read_bytes)
// until nLen bytes arrive or IOTimeOut ms pass, so the calling task sleeps
// instead of polling read() while it waits for a servo's reply. The old
// polling loop kept the servo task running nearly the whole time and starved
// lower-priority tasks on the same core (task watchdog on the UI task).
// A reply is delivered as soon as the line goes idle (RX timeout of 2
// symbols, ~20 us at 1 Mbaud), so this adds no meaningful latency.
int SCSerial::readSCS(unsigned char *nDat, int nLen)
{
	if(nLen <= 0){
		return 0;
	}
	pSerial->setTimeout(IOTimeOut);
	if(nDat){
		return (int)pSerial->readBytes(nDat, (size_t)nLen);
	}
	// Caller only wants the bytes consumed.
	unsigned char scratch[32];
	int Size = 0;
	while(Size < nLen){
		size_t want = (size_t)(nLen - Size);
		if(want > sizeof(scratch)){
			want = sizeof(scratch);
		}
		size_t got = pSerial->readBytes(scratch, want);
		Size += (int)got;
		if(got < want){
			break; // timed out
		}
	}
	return Size;
}

int SCSerial::writeSCS(unsigned char *nDat, int nLen)
{
	if(nDat==NULL){
		return 0;
	}
	return pSerial->write(nDat, nLen);
}

int SCSerial::writeSCS(unsigned char bDat)
{
	return pSerial->write(&bDat, 1);
}

void SCSerial::rFlushSCS()
{
	while(pSerial->read()!=-1);
}

void SCSerial::wFlushSCS()
{
}