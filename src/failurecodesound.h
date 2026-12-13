// The codes of Failure for recording and playing sound, recognising handwriting and speech,
// dictating, writing recordings out and reading aloud: the part of FailureCodes::Code
// (failurecode.h) that they are, included inside it and nowhere else, as their words are kept apart
// in failuresound.cpp.

#pragma once

// Enumerators read inside FailureCodes::Code, which clang-format can't see from here.
// The last has no comma: failurecode.h puts it after the include, for moc.
// clang-format off
    // Recording and playing sound (foundation, services).
    NoMicrophone,         // {}
    MicrophoneStopped,    // {}
    MicrophoneUnopened,   // {}
    NoSpeakers,           // {}
    SoundUnplayed,        // {}
    SpeakersUnopened,     // {}
    PacketTooLarge,       // {bytes}
    RecordingUnwritten,   // {the system's reason}
    SoundFileUnreadable,  // {path, the system's reason}
    OpusDecoderUnstarted, // {Opus's reason}
    NotOpus,              // {path}
    OpusWithoutSound,     // {path}
    OpusEncoderUnstarted, // {Opus's reason}
    FolderUnmade,         // {path}
    SoundFileUnwritten,   // {path, the system's reason}
    RecordingEnded,       // {}
    SoundUnencoded,       // {Opus's reason}
    // Recognising handwriting and speech (services); "where" is a recognizer's own words.
    NoInk,                 // {}
    RecordingUnreadable,   // {recording}
    RecordingEmpty,        // {recording}
    RecognitionCancelled,  // {}
    NoVisionServer,        // {the AI server's reason}
    StrokeUnreadable,      // {its number, the reason}
    RecognizerUnreachable, // {where, the network's reason}
    RecognizerBusy,        // {where, HTTP status}
    RecognizerRefusedKey,  // {where}
    RecognizerNoSpeech,    // {where}
    RecognizerNoModel,     // {where, model}
    RecognizerNoVision,    // {model, where}
    RecognizerAnswered,    // {where, what it said}
    RecognizerError,       // {where, HTTP status}
    WhisperMissing,        // {program}
    WhisperNoModel,        // {}
    WhisperNeedsWav,       // {file name}
    FfmpegFailed,          // {what it said}
    WhisperFailed,         // {what it said}
    WhisperNoTranscript,   // {}
    VoxtypeMissing,        // {program}
    VoxtypeNeedsWav,       // {file name}
    VoxtypeFailed,         // {what it said}
    // Dictating into a field (services, #148).
    DictationBusy,          // {}: another field is listened for
    DictationNothingHeard,  // {}
    VoxtypeDictationFailed, // {what it said}
    // Writing recordings out (formats, services; #151).
    NotTranscribed,       // {file name}: a recording in the library, not written out yet
    TranscriptUnwritten,  // {path, the system's reason}
    RecordingNeedsFfmpeg, // {file name}: neither a WAV nor an Opus recording, and no ffmpeg to read it
    TranscriptionStopped, // {}: stopped; what was written out is kept
    // Reading a book aloud (services; #73); "name" is the engine's, "where" a server's address.
    NoVoice,            // {}: neither Piper with a voice nor speech-dispatcher is installed
    PiperMissing,       // {}
    PiperNoVoice,       // {}
    DispatcherMissing,  // {}
    VoiceAiOff,         // {}: the AI is off, so no server is asked
    VoiceServerHosted,  // {where}: someone else's computer, and hosted servers aren't allowed for it
    VoiceServerFailed,  // {where, HTTP status or the network's reason}
    VoiceStopped,       // {name, what it said}
    VoiceUnplayed,      // {the player's reason}
    VoiceOpenAiNoKey,   // {}: OpenAI's voices, and no key for it (#147)
    VoiceModelRetired,  // {where, model}: the server retired the model, and there is none to fall back to (#162)
    VoiceKeyRefused,    // {where}: the server didn't accept the key (OpenAI's Realtime API, #169)
    VoiceNoSound,       // {where}: it answered a sentence to read aloud without its sound (#169)
    NothingToReadAloud  // {}: pages of pictures
    // clang-format on
