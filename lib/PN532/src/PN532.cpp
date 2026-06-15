/**************************************************************************
    @file     PN532.cpp
    @author   Adafruit Industries, Elmü
    @license  BSD (see license.txt)

	  Driver for NXP's PN532 NFC/13.56MHz RFID Transceiver

	  This is a library for the Adafruit PN532 NFC/RFID breakout board.
	  This library works with the Adafruit NFC breakout
	  ----> https://www.adafruit.com/products/364

	  Check out the links above for our tutorials and wiring diagrams
	  These chips use SPI or I2C to communicate.

	  Adafruit invests time and resources providing this open source code,
	  please support Adafruit and open-source hardware by purchasing products from Adafruit!

    ----------------------------------------------------------
    April 2016, modifications by Elmü:
    The code from Adafruit was a VERY SLOPPY code just for testing and playing around but not usable for production.
    It has been rewritten completely by Elmü.
    IRQ is not required anymore in I2C mode. Now the software handshake is used instead.
    Removed all compiler warnings that appeared when compiling Adafruit code.
    Bugfix: Adafruit used strncmp() to compare binary data which is completey wrong -> replaced with memcmp()
    Bugfix: (Severe bug) Adafruit code does not check for valid return packets. The checksum is completely irgnored. Bytes received before the start code are not skipped!
    Bugfix: (Severe bug) Adafruit code used a timeout = 0 (wait forever). This is completely wrong. If the chip does not respond, the code hangs forever!
    Bugfix: Adafruit code does not allow to distinguish why readPassiveTargetID() returns false. (because there is no card or because of communication problem?)
    Added support for Value blocks (in Classic.cpp)
    Added memory Dump (in Classic.cpp)
    AuthenticateDataBlock(), ReadDataBlock() and WriteDataBlock() rewritten (in Classic.cpp)
    Implemented the correct wake up procedure (sending PN532_WAKEUP) instead of sending getFirmwareVersion.
    Debug output was buggy: The checksum bytes were displayed as 0xFFFFFFFC instead of 0xFC and removed useless "0x" before each byte.
    Detailed debug output was missing. Added display of valid data bytes inside the packet.
    SPI slow speed added (using Software SPI to get 10kHz clock)
    getFirmwareVersion() was a very clumsy and cryptic command -> completely rewritten
    writeGPIO() rewritten -> no warning about wrong usage anymore.
    setPassiveActivationRetries() did not have any error checking at all.
    Ugly code in writecommand() completely rewritten
    Crappy code like this removed:   int offset = mb_UsingSPI ? 5 : 6;
    ----------------------------------------------------------
    Check for a new version on http://www.codeproject.com/Articles/1096861/DIY-electronic-RFID-Door-Lock-with-Battery-Backup
    ----------------------------------------------------------
    July 2025, modifications by schokoo:
    Added fine-grained TagType enum (Mini, Classic 1K/4K, Ultralight, DESFire, etc.)
    Added TagInfo struct for rich UID/ATQA/SAK output
    Added ClassifyTag() helper for exact card type detection
    Added ReadPassiveTargetInfo() method (returns TagInfo with classification)
    Tag reading via ReadPassiveTargetInfo()
    CheckPN532Status now only reports when debug > 0
**************************************************************************/

#include "PN532.h"

/**************************************************************************
    Constructor
**************************************************************************/
PN532::PN532()
{
    mu8_ClkPin     = 0;
    mu8_MisoPin    = 0;  
    mu8_MosiPin    = 0;  
    mu8_SselPin    = 0;  
    mu8_ResetPin   = 0;
}

/**************************************************************************
    Initializes for hardware I2C usage.
    param  reset     The RSTPD_N pin
**************************************************************************/
#if PN532_MODE == 3
    void PN532::InitI2C(byte u8_Reset)
    {
        mu8_ResetPin = u8_Reset;
        Utils::SetPinMode(mu8_ResetPin, OUTPUT);
    }
#endif

/**************************************************************************
    Initializes for software SPI usage.
    param  clk       SPI clock pin (SCK)
    param  miso      SPI MISO pin
    param  mosi      SPI MOSI pin
    param  sel       SPI chip select pin (CS/SSEL)
    param  reset     Location of the RSTPD_N pin
**************************************************************************/
#if PN532_MODE == 2
    void PN532::InitSoftwareSPI(byte u8_Clk, byte u8_Miso, byte u8_Mosi, byte u8_Sel, byte u8_Reset)
    {
        mu8_ClkPin     = u8_Clk;
        mu8_MisoPin    = u8_Miso;
        mu8_MosiPin    = u8_Mosi;
        mu8_SselPin    = u8_Sel;
        mu8_ResetPin   = u8_Reset;
    
        Utils::SetPinMode(mu8_ResetPin, OUTPUT);  
        Utils::SetPinMode(mu8_SselPin,  OUTPUT);
        Utils::SetPinMode(mu8_ClkPin,   OUTPUT);   
        Utils::SetPinMode(mu8_MosiPin,  OUTPUT);
        Utils::SetPinMode(mu8_MisoPin,  INPUT);
    }
#endif

/**************************************************************************
    Initializes for hardware SPI uage.
    param  sel       SPI chip select pin (CS/SSEL)
    param  reset     Location of the RSTPD_N pin
**************************************************************************/
#if PN532_MODE == 1
    void PN532::InitHardwareSPI(byte u8_Sel, byte u8_Reset)
    {
        mu8_SselPin  = u8_Sel;
        mu8_ResetPin = u8_Reset;
    
        Utils::SetPinMode(mu8_ResetPin, OUTPUT);
        Utils::SetPinMode(mu8_SselPin,  OUTPUT);
    }
#endif

/**************************************************************************
    Reset the PN532, wake up and start communication
**************************************************************************/
void PN532::begin() 
{
    if (mu8_DebugLevel > 0) Utils::Print("\r\n*** begin()\r\n");

    Utils::WritePin(mu8_ResetPin, HIGH);
    Utils::DelayMilli(10);
    Utils::WritePin(mu8_ResetPin, LOW);
    Utils::DelayMilli(400);
    Utils::WritePin(mu8_ResetPin, HIGH);
    Utils::DelayMilli(10);  // Small delay required before taking other actions after reset. See datasheet section 12.23, page 209.
  
    #if (PN532_MODE == 1 || PN532_MODE == 2) 
    {
        #if PN532_MODE == 1
            SpiClass::Begin(PN532_HARD_SPI_CLOCK);
        #endif

        // Wake up the PN532 (chapter 7.2.11) -> send a sequence of 0x55 (dummy bytes)
        byte u8_Buffer[20];
        memset(u8_Buffer, PN532_WAKEUP, sizeof(u8_Buffer));
        SendPacket(u8_Buffer, sizeof(u8_Buffer));

        if (mu8_DebugLevel > 1)
        {
            Utils::Print("Send WakeUp packet: ");
            Utils::PrintHexBuf(u8_Buffer, sizeof(u8_Buffer), LF);
        }
    }
    #elif PN532_MODE == 3
    {
        I2cClass::Begin();
    }
    #endif
}

/**************************************************************************
    Enable / disable debug output to SerialClass
    0 = Off, 1 = high level debug, 2 = low level debug (more details)
**************************************************************************/
void PN532::SetDebugLevel(byte level)
{
    mu8_DebugLevel = level;
}

/**************************************************************************
    Gets the firmware version of the PN5xx chip
    returns:
    pIcType = Version of the IC. For PN532, this byte is 0x32
    pVersionHi, pVersionLo = Firmware version
    pFlags, bit 0 = Support of ISO 14443A
    pFlags, bit 1 = Support of ISO 14443B
    pFlags, bit 2 = Support of ISO 18092
**************************************************************************/
bool PN532::GetFirmwareVersion(byte* pIcType, byte* pVersionHi, byte* pVersionLo, byte* pFlags) 
{
    if (mu8_DebugLevel > 0) Utils::Print("\r\n*** GetFirmwareVersion()\r\n");
    
    mu8_PacketBuffer[0] = PN532_COMMAND_GETFIRMWAREVERSION;
    if (!SendCommandCheckAck(mu8_PacketBuffer, 1))
        return 0;

    byte len = ReadData(mu8_PacketBuffer, 13);
    if (len != 6 || mu8_PacketBuffer[1] != PN532_COMMAND_GETFIRMWAREVERSION + 1)
    {
        Utils::Print("GetFirmwareVersion failed\r\n");
        return false;
    }

    *pIcType    = mu8_PacketBuffer[2];
    *pVersionHi = mu8_PacketBuffer[3];
    *pVersionLo = mu8_PacketBuffer[4];
    *pFlags     = mu8_PacketBuffer[5];    
    return true;
}

/**************************************************************************
    Configures the SAM (Secure Access Module)
**************************************************************************/
bool PN532::SamConfig(void)
{
    if (mu8_DebugLevel > 0) Utils::Print("\r\n*** SamConfig()\r\n");
  
    mu8_PacketBuffer[0] = PN532_COMMAND_SAMCONFIGURATION;
    mu8_PacketBuffer[1] = 0x01; // normal mode;
    mu8_PacketBuffer[2] = 0x14; // timeout 50ms * 20 = 1 second
    mu8_PacketBuffer[3] = 0x01; // use IRQ pin!
  
    if (!SendCommandCheckAck(mu8_PacketBuffer, 4))
        return false;
  
    byte len = ReadData(mu8_PacketBuffer, 9);
    if (len != 2 || mu8_PacketBuffer[1] != PN532_COMMAND_SAMCONFIGURATION + 1)
    {
        Utils::Print("SamConfig failed\r\n");
        return false;
    }
    return true;
}

/**************************************************************************
    Sets the amount of reties that the PN532 tries to activate a target
**************************************************************************/
bool PN532::SetPassiveActivationRetries() 
{
    if (mu8_DebugLevel > 0) Utils::Print("\r\n*** SetPassiveActivationRetries()\r\n");
  
    mu8_PacketBuffer[0] = PN532_COMMAND_RFCONFIGURATION;
    mu8_PacketBuffer[1] = 5;    // Config item 5 (MaxRetries)
    mu8_PacketBuffer[2] = 0xFF; // MxRtyATR (default = 0xFF)
    mu8_PacketBuffer[3] = 0x01; // MxRtyPSL (default = 0x01)
    mu8_PacketBuffer[4] = 3;    // one retry is enough for Mifare Classic but Desfire is slower (if you modify this, you must also modify PN532_TIMEOUT!)
    
    if (!SendCommandCheckAck(mu8_PacketBuffer, 5))
        return false;
  
    byte len = ReadData(mu8_PacketBuffer, 9);
    if (len != 2 || mu8_PacketBuffer[1] != PN532_COMMAND_RFCONFIGURATION + 1)
    {
        Utils::Print("SetPassiveActivationRetries failed\r\n");
        return false;
    }
    return true;
}

/**************************************************************************
    Turns the RF field off.
    When the field is on, the PN532 consumes approx 110 mA
    When the field is off, the PN532 consumes approx 18 mA
    The RF field is turned on again by ReadPassiveTargetInfo().
**************************************************************************/
bool PN532::SwitchOffRfField() 
{
    if (mu8_DebugLevel > 0) Utils::Print("\r\n*** SwitchOffRfField()\r\n");
  
    mu8_PacketBuffer[0] = PN532_COMMAND_RFCONFIGURATION;
    mu8_PacketBuffer[1] = 1; // Config item 1 (RF Field)
    mu8_PacketBuffer[2] = 0; // Field Off
    
    if (!SendCommandCheckAck(mu8_PacketBuffer, 3))
        return false;
  
    byte len = ReadData(mu8_PacketBuffer, 9);
    if (len != 2 || mu8_PacketBuffer[1] != PN532_COMMAND_RFCONFIGURATION + 1)
    {
        Utils::Print("SwitchOffRfField failed\r\n");
        return false;
    }
    return true;
}

/**************************************************************************/
/*!
    Writes an 8-bit value that sets the state of the PN532's GPIO pins

    All pins that can not be used as GPIO should ALWAYS be left high
    (value = 1) or the system will become unstable and a HW reset
    will be required to recover the PN532.

    pinState[0] (01) = P30   Can be used as GPIO
    pinState[1] (02) = P31   Can be used as GPIO
    pinState[2] (04) = P32   *** RESERVED (Must be set) ***
    pinState[3] (08) = P33   Can be used as GPIO
    pinState[4] (10) = P34   *** RESERVED (Must be set) ***
    pinState[5] (20) = P35   Can be used as GPIO

    This function is not used. The original intention was to drive a LED that 
    is connected to the PN532 board. But the pins deliver so few current 
    that a connected LED is very dark. (even if connected without resistor!)
    Additionally the red LED cannot be connected to the PN532 because it should
    flash if there is a communication error with the PN532. But if there is a
    communication problem the command WRITEGPIO will never arrive at the PN532
    and the red LED would never flash.
*/
/**************************************************************************/
bool PN532::WriteGPIO(bool P30, bool P31, bool P33, bool P35)
{
    if (mu8_DebugLevel > 0) Utils::Print("\r\n*** WriteGPIO()\r\n");
  
    byte pinState = (P30 ? PN532_GPIO_P30 : 0) |
                    (P31 ? PN532_GPIO_P31 : 0) |
                           PN532_GPIO_P32      |
                    (P33 ? PN532_GPIO_P33 : 0) |
                           PN532_GPIO_P34      |
                    (P35 ? PN532_GPIO_P35 : 0);

    mu8_PacketBuffer[0] = PN532_COMMAND_WRITEGPIO;
    mu8_PacketBuffer[1] = PN532_GPIO_VALIDATIONBIT | pinState;  // P3 Pins
    mu8_PacketBuffer[2] = 0x00;                                 // P7 GPIO Pins (not used ... taken by SPI)
                    
    if (!SendCommandCheckAck(mu8_PacketBuffer, 3))
        return false;
  
    byte len = ReadData(mu8_PacketBuffer, 9);
    if (len != 2 || mu8_PacketBuffer[1] != PN532_COMMAND_WRITEGPIO + 1)
    {
        Utils::Print("WriteGPIO failed\r\n");
        return false;
    }
    return true;
}



/**************************************************************************
    The goal of this command is to select the target. (Initialization, anti-collision loop and Selection)
    If the target is already selected, no action is performed and Status OK is returned. 
**************************************************************************/
bool PN532::SelectCard()
{
    if (mu8_DebugLevel > 0) Utils::Print("\r\n*** SelectCard()\r\n");
  
    mu8_PacketBuffer[0] = PN532_COMMAND_INSELECT;
    mu8_PacketBuffer[1] = 1; // Target 1

    if (!SendCommandCheckAck(mu8_PacketBuffer, 2))
        return false;
  
    byte len = ReadData(mu8_PacketBuffer, 10);
    if (len < 3 || mu8_PacketBuffer[1] != PN532_COMMAND_INSELECT + 1)
    {
        Utils::Print("Select failed\r\n");
        return false;
    }

    return CheckPN532Status(mu8_PacketBuffer[2]);
}

/**************************************************************************
    The goal of this command is to deselect the target. 
    The PN532 keeps all the information relative to this target (also certain error status).  
    This function is required due to a stupid behaviour with Mifare Classic:
    When AuthenticateDataBlock() has failed for a sector, you also get an
    authentication error for the next sector although you have passed the correct key.
    So, after an authentication error you must first deselect the card before
    authenticating a new sector!
**************************************************************************/
bool PN532::DeselectCard()
{
    if (mu8_DebugLevel > 0) Utils::Print("\r\n*** DeselectCard()\r\n");
  
    mu8_PacketBuffer[0] = PN532_COMMAND_INDESELECT;
    mu8_PacketBuffer[1] = 0; // Deselect all cards

    if (!SendCommandCheckAck(mu8_PacketBuffer, 2))
        return false;
  
    byte len = ReadData(mu8_PacketBuffer, 10);
    if (len < 3 || mu8_PacketBuffer[1] != PN532_COMMAND_INDESELECT + 1)
    {
        Utils::Print("Deselect failed\r\n");
        return false;
    }

    return CheckPN532Status(mu8_PacketBuffer[2]);
}

/**************************************************************************
    The goal of this command is to release the target.
    Releasing a target means that the host controller has finished the communication with 
    the target, so the PN532 erases all the information relative to it. 
**************************************************************************/
bool PN532::ReleaseCard()
{
    if (mu8_DebugLevel > 0) Utils::Print("\r\n*** ReleaseCard()\r\n");
  
    mu8_PacketBuffer[0] = PN532_COMMAND_INRELEASE;
    mu8_PacketBuffer[1] = 0; // Deselect all cards

    if (!SendCommandCheckAck(mu8_PacketBuffer, 2))
        return false;
  
    byte len = ReadData(mu8_PacketBuffer, 10);
    if (len < 3 || mu8_PacketBuffer[1] != PN532_COMMAND_INRELEASE + 1)
    {
        Utils::Print("Release failed\r\n");
        return false;
    }

    return CheckPN532Status(mu8_PacketBuffer[2]);
}

/**************************************************************************
    This function is private
    It checks the status byte that is returned by some commands.
    See chapter 7.1 in the manual.
    u8_Status = the status byte
**************************************************************************/
bool PN532::CheckPN532Status(byte u8_Status)
{
    // Bits 0...5 contain the error code.
    u8_Status &= 0x3F;

    if (u8_Status == 0)
        return true;
    if (mu8_DebugLevel > 0) {
        char s8_Buf[50];
        sprintf(s8_Buf, "PN532 Error 0x%02X: ", u8_Status);
        Utils::Print(s8_Buf);

        switch (u8_Status)
        {
            case 0x01: 
                Utils::Print("Timeout\r\n");
                return false;
            case 0x02: 
                Utils::Print("CRC error\r\n");
                return false;
            case 0x03: 
                Utils::Print("Parity error\r\n");
                return false;
            case 0x04: 
                Utils::Print("Wrong bit count during anti-collision\r\n");
                return false;
            case 0x05: 
                Utils::Print("Framing error\r\n");
                return false;
            case 0x06: 
                Utils::Print("Abnormal bit collision\r\n");
                return false;
            case 0x07: 
                Utils::Print("Insufficient communication buffer\r\n");
                return false;
            case 0x09: 
                Utils::Print("RF buffer overflow\r\n");
                return false;
            case 0x0A: 
                Utils::Print("RF field has not been switched on\r\n");
                return false;
            case 0x0B: 
                Utils::Print("RF protocol error\r\n");
                return false;
            case 0x0D: 
                Utils::Print("Overheating\r\n");
                return false;
            case 0x0E: 
                Utils::Print("Internal buffer overflow\r\n");
                return false;
            case 0x10: 
                Utils::Print("Invalid parameter\r\n");
                return false;
            case 0x12: 
                Utils::Print("Command not supported\r\n");
                return false;
            case 0x13: 
                Utils::Print("Wrong data format\r\n");
                return false;
            case 0x14:
                Utils::Print("Authentication error\r\n");
                return false;
            case 0x23:
                Utils::Print("Wrong UID check byte\r\n");
                return false;
            case 0x25:
                Utils::Print("Invalid device state\r\n");
                return false;
            case 0x26:
                Utils::Print("Operation not allowed\r\n");
                return false;
            case 0x27:
                Utils::Print("Command not acceptable\r\n");
                return false;
            case 0x29:
                Utils::Print("Target has been released\r\n");
                return false;
            case 0x2A:
                Utils::Print("Card has been exchanged\r\n");
                return false;
            case 0x2B:
                Utils::Print("Card has disappeared\r\n");
                return false;
            case 0x2C:
                Utils::Print("NFCID3 initiator/target mismatch\r\n");
                return false;
            case 0x2D:
                Utils::Print("Over-current\r\n");
                return false;
            case 0x2E:
                Utils::Print("NAD msssing\r\n");
                return false;
            default:
                Utils::Print("Undocumented error\r\n");
                return false;
        }
    }
    return false;
}

// ########################################################################
// ####                      LOW LEVEL FUNCTIONS                      #####
// ########################################################################


/**************************************************************************
    Return true if the PN532 is ready with a response.
**************************************************************************/
bool PN532::IsReady() 
{
    #if (PN532_MODE == 1 || PN532_MODE == 2) 
    {
        Utils::WritePin(mu8_SselPin, LOW);
        Utils::DelayMilli(2); // INDISPENSABLE!! Otherwise reads bullshit

        if (mu8_DebugLevel > 2) Utils::Print("IsReady(): write STATUSREAD\r\n");

        SpiWrite(PN532_SPI_STATUSREAD);
        byte u8_Ready = SpiRead();

        if (mu8_DebugLevel > 2)
        {
            Utils::Print("IsReady(): read ");
            Utils::PrintHex8(u8_Ready, LF);
        }
    
        Utils::WritePin(mu8_SselPin, HIGH);
        Utils::DelayMicro(PN532_SOFT_SPI_DELAY);
        
        return u8_Ready == PN532_SPI_READY; // 0x01
    }
    #elif PN532_MODE == 3
    { 
        // After reading this byte, the bus must be released with a Stop condition
        I2cClass::RequestFrom((byte)PN532_I2C_ADDRESS, (byte)1);

        // PN532 Manual chapter 6.2.4: Before the data bytes the chip sends a Ready byte.
        byte u8_Ready = I2cClass::Read();
        if (mu8_DebugLevel > 2)
        {
            Utils::Print("IsReady(): read ");
            Utils::PrintHex8(u8_Ready, LF);
        }        
        
        return u8_Ready == PN532_I2C_READY; // 0x01
    }
    #endif
}

/**************************************************************************
    Waits until the PN532 is ready.
**************************************************************************/
bool PN532::WaitReady() 
{
    uint16_t timer = 0;
    while (!IsReady()) 
    {
        if (timer >= PN532_TIMEOUT) 
        {
            Utils::Print("WaitReady() -> TIMEOUT\r\n");
            return false;
        }
        Utils::DelayMilli(10);
        timer += 10;        
    }
    return true;
}

/**************************************************************************
    Sends a command and waits a specified period for the ACK
    param cmd       Pointer to the command buffer
    param cmdlen    The size of the command in bytes

    returns  true  if everything is OK, 
             false if timeout occured before an ACK was recieved
**************************************************************************/
bool PN532::SendCommandCheckAck(byte *cmd, byte cmdlen) 
{
    WriteCommand(cmd, cmdlen);
    return ReadAck();
}

/**************************************************************************
    Writes a command to the PN532, inserting the
    preamble and required frame details (checksum, len, etc.)

    param  cmd       Command buffer
    param  cmdlen    Command length in bytes
**************************************************************************/
void PN532::WriteCommand(byte* cmd, byte cmdlen)
{
    byte TxBuffer[PN532_PACKBUFFSIZE + 10];
    int P=0;
    TxBuffer[P++] = PN532_PREAMBLE;    // 00
    TxBuffer[P++] = PN532_STARTCODE1;  // 00
    TxBuffer[P++] = PN532_STARTCODE2;  // FF
    TxBuffer[P++] = cmdlen + 1;
    TxBuffer[P++] = 0xFF - cmdlen;
    TxBuffer[P++] = PN532_HOSTTOPN532; // D4
    
    for (byte i=0; i<cmdlen; i++) 
    {
        TxBuffer[P++] = cmd[i];
    }

    byte checksum = 0;
    for (byte i=0; i<P; i++) 
    {
       checksum += TxBuffer[i];
    }

    TxBuffer[P++] = ~checksum;
    TxBuffer[P++] = PN532_POSTAMBLE; // 00

    SendPacket(TxBuffer, P);
   
    if (mu8_DebugLevel > 1)
    {
        Utils::Print("Sending:  ");
        Utils::PrintHexBuf(TxBuffer, P, LF, 5, cmdlen + 6);
    }
}

/**************************************************************************
    Send a data packet
**************************************************************************/
void PN532::SendPacket(byte* buff, byte len)
{
    #if (PN532_MODE == 1 || PN532_MODE == 2) 
    {
        Utils::WritePin(mu8_SselPin, LOW);
        Utils::DelayMilli(2);  // INDISPENSABLE!!

        if (mu8_DebugLevel > 2) Utils::Print("WriteCommand(): write DATAWRITE\r\n");
        SpiWrite(PN532_SPI_DATAWRITE);

        for (byte i=0; i<len; i++) 
        {
            SpiWrite(buff[i]);
        }

        Utils::WritePin(mu8_SselPin, HIGH);
        Utils::DelayMicro(PN532_SOFT_SPI_DELAY);
    }
    #elif PN532_MODE == 3
    {
        Utils::DelayMilli(2); // delay is for waking up the board
    
        I2cClass::BeginTransmission(PN532_I2C_ADDRESS);
        for (byte i=0; i<len; i++) 
        {
            I2cClass::Write(buff[i]);
        }   
        I2cClass::EndTransmission();
    }
    #endif
}

/**************************************************************************
    Read the ACK packet (acknowledge)
**************************************************************************/
bool PN532::ReadAck() 
{
    const byte Ack[] = {0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00};
    byte ackbuff[sizeof(Ack)];
    
    // ATTENTION: Never read more than 6 bytes here!
    // The PN532 has a bug in SPI mode which results in the first byte of the response missing if more than 6 bytes are read here!
    if (!ReadPacket(ackbuff, sizeof(ackbuff)))
        return false; // Timeout

    if (mu8_DebugLevel > 2)
    {
        Utils::Print("Read ACK: ");
        Utils::PrintHexBuf(ackbuff, sizeof(ackbuff), LF);
    }
    
    if (memcmp(ackbuff, Ack, sizeof(Ack)) != 0)
    {
        Utils::Print("*** No ACK frame received\r\n");
        return false;
    }
    return true;
}

/**************************************************************************
    Reads n bytes of data from the PN532 via SPI or I2C and checks for valid data.
    param  buff      Pointer to the buffer where data will be written
    param  len       Number of bytes to read
    returns the number of bytes that have been copied to buff (< len) or 0 on error
**************************************************************************/
byte PN532::ReadData(byte* buff, byte len) 
{ 
    byte RxBuffer[PN532_PACKBUFFSIZE];
        
    const byte MIN_PACK_LEN = 2 /*start bytes*/ + 2 /*length + length checksum */ + 1 /*checksum*/;
    if (len < MIN_PACK_LEN || len > PN532_PACKBUFFSIZE)
    {
        Utils::Print("ReadData(): len is invalid\r\n");
        return 0;
    }
    
    if (!ReadPacket(RxBuffer, len))
        return 0; // timeout

    // The following important validity check was completely missing in Adafruit code (added by Elmü)
    // PN532 documentation says (chapter 6.2.1.6): 
    // Before the start code (0x00 0xFF) there may be any number of additional bytes that must be ignored.
    // After the checksum there may be any number of additional bytes that must be ignored.
    // This function returns ONLY the pure data bytes:
    // any leading bytes -> skipped (never seen, but documentation says to ignore them)
    // preamble   0x00   -> skipped (optional, the PN532 does not send it always!!!!!)
    // start code 0x00   -> skipped
    // start code 0xFF   -> skipped
    // length            -> skipped
    // length checksum   -> skipped
    // data[0...n]       -> returned to the caller (first byte is always 0xD5)
    // checksum          -> skipped
    // postamble         -> skipped (optional, the PN532 may not send it!)
    // any bytes behind  -> skipped (never seen, but documentation says to ignore them)

    const char* Error = NULL;
    int Brace1 = -1;
    int Brace2 = -1;
    int dataLength = 0;
    do
    {
        int startCode = -1;
        for (int i=0; i<=len-MIN_PACK_LEN; i++)
        {
            if (RxBuffer[i]   == PN532_STARTCODE1 && 
                RxBuffer[i+1] == PN532_STARTCODE2)
            {
                startCode = i;
                break;
            }
        }

        if (startCode < 0)
        {
            Error = "ReadData() -> No Start Code\r\n";
            break;
        }
        
        int pos = startCode + 2;
        dataLength      = RxBuffer[pos++];
        int lengthCheck = RxBuffer[pos++];
        if ((dataLength + lengthCheck) != 0x100)
        {
            Error = "ReadData() -> Invalid length checksum\r\n";
            break;
        }
    
        if (len < startCode + MIN_PACK_LEN + dataLength)
        {
            Error = "ReadData() -> Packet is longer than requested length\r\n";
            break;
        }

        Brace1 = pos;
        for (int i=0; i<dataLength; i++)
        {
            buff[i] = RxBuffer[pos++]; // copy the pure data bytes in the packet
        }
        Brace2 = pos;

        // All returned data blocks must start with PN532TOHOST (0xD5)
        if (dataLength < 1 || buff[0] != PN532_PN532TOHOST) 
        {
            Error = "ReadData() -> Invalid data (no PN532TOHOST)\r\n";
            break;
        }
    
        byte checkSum = 0;
        for (int i=startCode; i<pos; i++)
        {
            checkSum += RxBuffer[i];
        }
    
        if (checkSum != (byte)(~RxBuffer[pos]))
        {
            Error = "ReadData() -> Invalid checksum\r\n";
            break;
        }
    }
    while(false); // This is not a loop. Avoids using goto by using break.

    // Always print the package, even if it was invalid.
    if (mu8_DebugLevel > 1)
    {
        Utils::Print("Response: ");
        Utils::PrintHexBuf(RxBuffer, len, LF, Brace1, Brace2);
    }
    
    if (Error)
    {
        Utils::Print(Error);
        return 0;
    }

    return dataLength;
}

/**************************************************************************
    Reads n bytes of data from the PN532 via SPI or I2C and does NOT check for valid data.
    param  buff      Pointer to the buffer where data will be written
    param  len       Number of bytes to read
**************************************************************************/
bool PN532::ReadPacket(byte* buff, byte len)
{ 
    if (!WaitReady())
        return false;
        
    #if (PN532_MODE == 1 || PN532_MODE == 2) 
    {
        Utils::WritePin(mu8_SselPin, LOW);
        Utils::DelayMilli(2); // INDISPENSABLE!! Otherwise reads bullshit

        if (mu8_DebugLevel > 2)  Utils::Print("ReadPacket(): write DATAREAD\r\n");
        SpiWrite(PN532_SPI_DATAREAD);
    
        for (byte i=0; i<len; i++) 
        {
            Utils::DelayMilli(1);
            buff[i] = SpiRead();
        }
    
        Utils::WritePin(mu8_SselPin, HIGH);
        Utils::DelayMicro(PN532_SOFT_SPI_DELAY);
        return true;
    }
    #elif PN532_MODE == 3
    {
        Utils::DelayMilli(2);
    
        // read (n+1 to take into account leading Ready byte)
        I2cClass::RequestFrom((byte)PN532_I2C_ADDRESS, (byte)(len+1));

        // PN532 Manual chapter 6.2.4: Before the data bytes the chip sends a Ready byte.
        // It is ignored here because it has been checked already in isready()
        byte u8_Ready = I2cClass::Read();
        if (mu8_DebugLevel > 2)
        {
            Utils::Print("ReadPacket(): read ");
            Utils::PrintHex8(u8_Ready, LF);
        }        
        
        for (byte i=0; i<len; i++) 
        {
            Utils::DelayMilli(1);
            buff[i] = I2cClass::Read();
        }
        return true;
    }
    #endif
}

/**************************************************************************
    SPI write one byte
**************************************************************************/
void PN532::SpiWrite(byte c) 
{
    #if PN532_MODE == 1
    {
        SpiClass::Transfer(c);
    }
    #elif PN532_MODE == 2
    {
        Utils::WritePin(mu8_ClkPin, HIGH);
        Utils::DelayMicro(PN532_SOFT_SPI_DELAY);
    
        for (int i=1; i<=128; i<<=1) 
        {
            Utils::WritePin(mu8_ClkPin, LOW);
            Utils::DelayMicro(PN532_SOFT_SPI_DELAY);
            
            byte level = (c & i) ? HIGH : LOW;
            Utils::WritePin(mu8_MosiPin, level);
            Utils::DelayMicro(PN532_SOFT_SPI_DELAY);        
      
            Utils::WritePin(mu8_ClkPin, HIGH);
            Utils::DelayMicro(PN532_SOFT_SPI_DELAY);
        }
    }
    #endif
}

/**************************************************************************
    SPI read one byte
**************************************************************************/
byte PN532::SpiRead(void) 
{
    #if PN532_MODE == 1
    {
        return SpiClass::Transfer(0x00);
    }
    #elif PN532_MODE == 2
    {
        Utils::WritePin(mu8_ClkPin, HIGH);
        Utils::DelayMicro(PN532_SOFT_SPI_DELAY);

        int x=0;    
        for (int i=1; i<=128; i<<=1) 
        {
            if (Utils::ReadPin(mu8_MisoPin)) 
            {
                x |= i;
            }
            Utils::WritePin(mu8_ClkPin, LOW);
            Utils::DelayMicro(PN532_SOFT_SPI_DELAY);
            Utils::WritePin(mu8_ClkPin, HIGH);
            Utils::DelayMicro(PN532_SOFT_SPI_DELAY);
        }
        return x;
    }
    #else
    {
        return 0; // This code will never execute. Just for the compiler not to complain.
    }
    #endif
}

// SAK-primary classification. UID length only needed for Ultralight (SAK=0x00 + 7B).
TagType PN532::ClassifyTag(uint8_t sak, uint8_t uid_len)
{
    switch (sak) {
        case 0x08: return TagType::kMifareClassic1K;
        case 0x18: return TagType::kMifareClassic4K;
        case 0x09: return TagType::kMifareMini;
        case 0x10: return TagType::kMifarePlusSL2;
        case 0x20: return TagType::kDesfire;
        case 0x00: return (uid_len == 7) ? TagType::kMifareUltralight : TagType::kUnknown;
        default:   return TagType::kUnknown;
    }
}

// Read and classify tag — returns UID, ATQA, SAK, ATS, TagType
bool PN532::ReadPassiveTargetInfo(TagInfo* out)
{
    if (!out) return false;

    memset(out, 0, sizeof(TagInfo));
    out->type = TagType::kUnknown;

    mu8_PacketBuffer[0] = PN532_COMMAND_INLISTPASSIVETARGET;
    mu8_PacketBuffer[1] = 1;
    mu8_PacketBuffer[2] = CARD_TYPE_106KB_ISO14443A;

    if (!SendCommandCheckAck(mu8_PacketBuffer, 3))
        return false;

    // 48 bytes: room for 7B UID + up to 20B ATS
    byte len = ReadData(mu8_PacketBuffer, 48);
    if (len < 3 || mu8_PacketBuffer[1] != PN532_COMMAND_INLISTPASSIVETARGET + 1)
        return false;

    if (mu8_PacketBuffer[2] != 1)
        return true; // no card present

    uint16_t atqa    = ((uint16_t)mu8_PacketBuffer[4] << 8) | mu8_PacketBuffer[5];
    uint8_t  sak     = mu8_PacketBuffer[6];
    uint8_t  uid_len = mu8_PacketBuffer[7];
    if (uid_len != 4 && uid_len != 7)
        return true;

    memcpy(out->uid, mu8_PacketBuffer + 8, uid_len);
    out->uid_len = uid_len;
    out->atqa    = atqa;
    out->sak     = sak;
    out->type    = ClassifyTag(sak, uid_len);

    // Parse ATS if present (ISO 14443-4 cards: DESFire, Plus SL2/SL3)
    uint8_t ats_offset = 8 + uid_len;
    if (ats_offset < len && mu8_PacketBuffer[ats_offset] > 0) {
        uint8_t ats_total = mu8_PacketBuffer[ats_offset];
        if (ats_total > sizeof(out->ats)) ats_total = sizeof(out->ats);
        if (ats_offset + ats_total <= len) {
            memcpy(out->ats, mu8_PacketBuffer + ats_offset, ats_total);
            out->ats_len = ats_total;
        }
    }

    if (mu8_DebugLevel > 0) {
        Utils::Print("Card UID:    ");
        Utils::PrintHexBuf(out->uid, out->uid_len, LF);

        char s8_Buf[80];
        sprintf(s8_Buf, "ATQA=0x%04X SAK=0x%02X Type=%d", out->atqa, out->sak, (int)out->type);
        Utils::Print(s8_Buf, LF);

        if (out->ats_len > 0) {
            Utils::Print("ATS:         ");
            Utils::PrintHexBuf(out->ats, out->ats_len, LF);
        }
    }

    return true;
}