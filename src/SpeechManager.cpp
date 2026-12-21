//
//  SpeechManager.cpp
//  CocoaExecutor
//
//  Created by C.W. Betts on 8/4/14.
//  Copyright (c) 2014 C.W. Betts. All rights reserved.
//

#include <base/common.h>
#include <SpeechManager.h>
#include <error/error.h>

using namespace Executor;

NumVersion Executor::C_SpeechManagerVersion()
{
    warning_unimplemented("");
    return 0;
}

int16_t Executor::C_SpeechBusy()
{
    warning_unimplemented("");
    return 0;
}

int16_t Executor::C_SpeechBusySystemWide()
{
    warning_unimplemented("");
    return 0;
}

OSErr Executor::C_CountVoices(GUEST<int16_t> *numVoices)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_DisposeSpeechChannel(SpeechChannel chan)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_SpeakString(ConstStringPtr textToBeSpoken)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_StopSpeech(SpeechChannel chan)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_ContinueSpeech(SpeechChannel chan)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_GetIndVoice(int16_t index, VoiceSpec *voice)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_NewSpeechChannel(VoiceSpec *voice, GUEST<SpeechChannel> *chan)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_StopSpeechAt(SpeechChannel chan, int32_t whereToStop)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_PauseSpeechAt(SpeechChannel chan, int32_t whereToPause)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_SetSpeechRate(SpeechChannel chan, Fixed rate)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_GetSpeechRate(SpeechChannel chan, GUEST<Fixed> *rate)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_SetSpeechPitch(SpeechChannel chan, Fixed pitch)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_GetSpeechPitch(SpeechChannel chan, GUEST<Fixed> *pitch)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_UseDictionary(SpeechChannel chan, Handle dictionary)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_MakeVoiceSpec(OSType creator, OSType id, VoiceSpec *voice)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_GetVoiceDescription(const VoiceSpec *voice,
                                      VoiceDescription *info,
                                      LONGINT infoLength)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_GetVoiceInfo(const VoiceSpec *voice, OSType selector,
                               void *voiceInfo)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_SpeakText(SpeechChannel chan, const void *textBuf,
                            ULONGINT textBytes)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_SetSpeechInfo(SpeechChannel chan, OSType selector,
                                const void *speechInfo)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_GetSpeechInfo(SpeechChannel chan, OSType selector,
                                void *speechInfo)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_SpeakBuffer(SpeechChannel chan, const void *textBuf,
                              ULONGINT textBytes, int32_t controlFlags)
{
    warning_unimplemented("");
    return paramErr;
}

OSErr Executor::C_TextToPhonemes(SpeechChannel chan, const void *textBuf,
                                 ULONGINT textBytes, Handle phonemeBuf,
                                 GUEST<LONGINT> *phonemeBytes)
{
    warning_unimplemented("");
    return paramErr;
}
