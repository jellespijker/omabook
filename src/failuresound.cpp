// The sentences of Failure's codes for recording and playing sound, recognising handwriting and
// speech, dictating, writing recordings out and reading aloud (failurecodesound.h). %1, %2... are a
// failure's arguments, in order.

#include <array>

#include "failurewords.h"

namespace {

using FailureWords::tr;

constexpr auto wordings = std::to_array<FailureWords::Wording>({
    {Failure::Code::NoMicrophone, tr("There is no microphone.")},
    {Failure::Code::MicrophoneStopped, tr("The microphone stopped giving sound.")},
    {Failure::Code::MicrophoneUnopened, tr("The microphone could not be opened.")},
    {Failure::Code::NoSpeakers, tr("There is nothing to play sound on.")},
    {Failure::Code::SoundUnplayed, tr("The sound could not be played.")},
    {Failure::Code::SpeakersUnopened, tr("The speakers could not be opened.")},
    {Failure::Code::PacketTooLarge, tr("A packet of %1 bytes is more than a page holds.")},
    {Failure::Code::RecordingUnwritten, tr("The recording could not be written: %1")},
    {Failure::Code::SoundFileUnreadable, tr("%1 could not be read: %2")},
    {Failure::Code::OpusDecoderUnstarted, tr("The Opus decoder did not start: %1")},
    {Failure::Code::NotOpus, tr("%1 is no Opus recording.")},
    {Failure::Code::OpusWithoutSound, tr("%1 ends before its sound begins.")},
    {Failure::Code::OpusEncoderUnstarted, tr("The Opus encoder did not start: %1")},
    {Failure::Code::FolderUnmade, tr("The folder for %1 could not be made.")},
    {Failure::Code::SoundFileUnwritten, tr("%1 could not be written: %2")},
    {Failure::Code::RecordingEnded, tr("The recording has ended.")},
    {Failure::Code::SoundUnencoded, tr("The sound could not be encoded: %1")},
    {Failure::Code::NoInk, tr("There is no ink to recognise.")},
    {Failure::Code::RecordingUnreadable, tr("The recording %1 can't be read.")},
    {Failure::Code::RecordingEmpty, tr("The recording %1 is empty.")},
    {Failure::Code::RecognitionCancelled, tr("The recognition was cancelled.")},
    {Failure::Code::NoVisionServer, tr("Handwriting is read by a vision model on your AI server: %1")},
    {Failure::Code::StrokeUnreadable, tr("Stroke %1 can't be read: %2")},
    {Failure::Code::RecognizerUnreachable, tr("%1 can't be reached now (%2).")},
    {Failure::Code::RecognizerBusy, tr("%1 is busy or starting (%2).")},
    {Failure::Code::RecognizerRefusedKey, tr("%1 didn't accept the key; put one in the settings.")},
    {Failure::Code::RecognizerNoSpeech, tr("%1 doesn't transcribe speech.")},
    {Failure::Code::RecognizerNoModel, tr("%1 has no model \"%2\".")},
    {Failure::Code::RecognizerNoVision, tr("The model %1 on %2 can't read pictures; choose one that can for handwriting.")},
    {Failure::Code::RecognizerAnswered, tr("%1 answered: %2")},
    {Failure::Code::RecognizerError, tr("%1 answered with an error (%2).")},
    {Failure::Code::WhisperMissing, tr("whisper.cpp isn't installed on this computer (there is no %1 command).")},
    {Failure::Code::WhisperNoModel,
     tr("whisper.cpp has no model to transcribe with; put a ggml model in ~/.local/share/whisper.cpp/models.")},
    {Failure::Code::WhisperNeedsWav, tr("whisper.cpp reads only WAV recordings, and ffmpeg isn't installed to make one of %1.")},
    {Failure::Code::FfmpegFailed, tr("ffmpeg couldn't read the recording: %1")},
    {Failure::Code::WhisperFailed, tr("whisper.cpp couldn't transcribe the recording: %1")},
    {Failure::Code::WhisperNoTranscript, tr("whisper.cpp wrote no transcript.")},
    {Failure::Code::VoxtypeMissing, tr("voxtype isn't installed on this computer (there is no %1 command).")},
    {Failure::Code::VoxtypeNeedsWav, tr("voxtype reads only WAV recordings, and ffmpeg isn't installed to make one of %1.")},
    {Failure::Code::VoxtypeFailed, tr("voxtype couldn't transcribe the recording: %1")},
    {Failure::Code::DictationBusy, tr("Omabook is already listening for another field. Stop that first.")},
    {Failure::Code::DictationNothingHeard,
     tr("Nothing was heard. Hold the microphone while you speak, or press it once to start and again to stop.")},
    {Failure::Code::VoxtypeDictationFailed, tr("voxtype's dictation couldn't be used: %1")},
    {Failure::Code::NotTranscribed,
     tr("%1 is a recording, and it isn't written out yet. Write it out from its details beside the shelf, and it reads here as text.")},
    {Failure::Code::TranscriptUnwritten, tr("The transcript can't be kept in %1: %2")},
    {Failure::Code::RecordingNeedsFfmpeg, tr("%1 is read with ffmpeg, which isn't installed. Install the ffmpeg package.")},
    {Failure::Code::TranscriptionStopped,
     tr("Writing out the recording stopped. What was written out is kept, and it goes on from there when it is started again.")},
    {Failure::Code::NoVoice,
     tr("Nothing on this computer reads aloud: install Piper (piper-tts) and a voice for it (piper-voices-en-us, say), or "
        "speech-dispatcher.")},
    {Failure::Code::PiperMissing, tr("Piper isn't installed on this computer (there is no piper-tts or piper command).")},
    {Failure::Code::PiperNoVoice,
     tr("Piper has no voice to read with; install one (piper-voices-en-us, say) or put a voice's .onnx file in "
        "~/.local/share/piper-voices.")},
    {Failure::Code::DispatcherMissing, tr("speech-dispatcher isn't installed on this computer (there is no spd-say command).")},
    {Failure::Code::VoiceAiOff, tr("The AI is off, so no server is asked to read aloud.")},
    {Failure::Code::VoiceServerHosted,
     tr("%1 is someone else's computer, and a book is read aloud only by your own servers, unless you allow hosted servers for it "
        "in the settings.")},
    {Failure::Code::VoiceServerFailed, tr("%1 couldn't read it aloud (%2).")},
    {Failure::Code::VoiceStopped, tr("%1 stopped reading aloud: %2")},
    {Failure::Code::VoiceUnplayed, tr("The sound couldn't be played: %1")},
    {Failure::Code::VoiceOpenAiNoKey,
     tr("OpenAI's voices need its API key: give it on the AI page, where it is kept in the keyring, or set OPENAI_API_KEY.")},
    {Failure::Code::VoiceModelRetired,
     tr("%1 has retired its speech model %2, so it can't read aloud with it: choose another for text to speech on the AI page.")},
    {Failure::Code::VoiceKeyRefused, tr("%1 didn't accept the API key for reading aloud; give another on the AI page.")},
    {Failure::Code::VoiceNoSound, tr("%1 answered without the sound of what it was to read aloud.")},
    {Failure::Code::NothingToReadAloud, tr("These pages are pictures, so there are no words to read aloud.")},
});

} // namespace

std::span<const FailureWords::Wording> FailureWords::sound() { return wordings; }
