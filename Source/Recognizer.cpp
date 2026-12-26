#include "Recognizer.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <whisper.h>
#include <cmath>

static const char* const modelUrl = "https://huggingface.co/ivrit-ai/whisper-large-v3-turbo-ggml/resolve/main/ggml-model.bin";

Recognizer::Recognizer() : juce::Thread ("Vocal Words recogniser")
{
    whisper_log_set ([] (ggml_log_level, const char*, void*) {}, nullptr);
}

Recognizer::~Recognizer()
{
    cancelPendingUpdate();
    signalThreadShouldExit();
    stopThread (-1);   // never kill it: it runs inside the host
}

juce::File Recognizer::modelFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
             .getChildFile ("Bareket Studio/Vocal Words/hebrew-model.bin");
}

void Recognizer::start (std::vector<float> mono, double sampleRate)
{
    if (isThreadRunning()) return;
    audio = std::move (mono);
    rate = sampleRate;
    progress = 0;
    { const juce::ScopedLock sl (lock); error.clear(); }
    stage = modelReady() ? Stage::loading : Stage::downloading;
    startThread (juce::Thread::Priority::low);
}

void Recognizer::cancel() { signalThreadShouldExit(); }

void Recognizer::fail (const juce::String& e)
{
    { const juce::ScopedLock sl (lock); error = e; }
    stage = Stage::failed;
}

bool Recognizer::download()
{
    // Several copies of the plugin share one model file
    juce::InterProcessLock ipl ("BareketVocalWordsModel");
    while (! ipl.enter (300))
        if (threadShouldExit()) return false;
    if (modelReady()) return true;

    const auto target = modelFile();
    const auto part = target.getSiblingFile ("hebrew-model.part");
    if (! target.getParentDirectory().createDirectory())
    {
        fail (he ("אין הרשאה לשמור את המודל במחשב"));
        return false;
    }

    for (int attempt = 0; attempt < 5 && ! threadShouldExit(); ++attempt)
    {
        if (attempt > 0) wait (2000);
        const juce::int64 have = part.getSize();
        int status = 0;
        auto in = juce::URL (modelUrl).createInputStream (
            juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                .withConnectionTimeoutMs (20000).withNumRedirectsToFollow (8).withStatusCode (&status)
                .withExtraHeaders (have > 0 ? "Range: bytes=" + juce::String (have) + "-" : juce::String()));
        if (in == nullptr) continue;
        if (status == 416) { part.deleteFile(); continue; }
        if (status != 200 && status != 206) continue;

        const juce::int64 base = status == 206 ? have : 0;
        const juce::int64 body = in->getTotalLength();
        const juce::int64 total = body > 0 ? base + body : -1;
        if (total > 0 && target.getBytesFreeOnVolume() < total - base + 200000000)
        {
            fail (he ("אין מספיק מקום בדיסק. צריך כ־2 ג׳יגה פנויים"));
            return false;
        }
        if (base == 0) part.deleteFile();
        juce::int64 done = base;
        {
            juce::FileOutputStream out (part);
            if (! out.openedOk()) { fail (he ("אי אפשר לכתוב לדיסק")); return false; }
            juce::HeapBlock<char> buf (1 << 16);
            while (! threadShouldExit())
            {
                const int got = in->read (buf, 1 << 16);
                if (got <= 0) break;
                if (! out.write (buf, (size_t) got)) { fail (he ("הכתיבה לדיסק נכשלה")); return false; }
                done += got;
                progress = (float) ((double) done / (double) (total > 0 ? total : 1620000000));
            }
        }
        if (threadShouldExit()) return false;
        const bool complete = total > 0 ? done == total : done > 1000000000;
        if (complete)
        {
            juce::FileInputStream check (part);
            if (check.openedOk() && (juce::uint32) check.readInt() == 0x67676d6cu)
            {
                if (part.moveFileTo (target)) return true;
                fail (he ("שמירת המודל נכשלה"));
                return false;
            }
            part.deleteFile();
        }
    }
    if (! threadShouldExit()) fail (he ("ההורדה נקטעה. בדקו את החיבור לאינטרנט ולחצו שוב, ההורדה תמשיך מאותה נקודה"));
    return false;
}

void Recognizer::run()
{
    if (! juce::SystemStats::hasAVX2())
    {
        fail (he ("המעבד במחשב הזה ישן מדי לזיהוי מילים. אפשר עדיין לסמן קטעים ביד על הגל"));
        return;
    }
    if (! modelReady())
    {
        stage = Stage::downloading;
        if (! download()) { if (stage != Stage::failed) stage = Stage::idle; return; }
    }
    if (threadShouldExit()) { stage = Stage::idle; return; }
    stage = Stage::loading;
    progress = 0;

    const double ratio = rate / 16000.0;
    std::vector<float> mono ((size_t) ((double) audio.size() / ratio));
    audio.resize (audio.size() + 64, 0.0f);
    if (ratio > 1.0)   // gentle low-pass before going down to 16 kHz
    {
        juce::IIRFilter f1, f2;
        const auto c = juce::IIRCoefficients::makeLowPass (rate, 7000.0);
        f1.setCoefficients (c); f2.setCoefficients (c);
        f1.processSamples (audio.data(), (int) audio.size());
        f2.processSamples (audio.data(), (int) audio.size());
    }
    juce::LagrangeInterpolator interp;
    interp.process (ratio, audio.data(), mono.data(), (int) mono.size());

    auto found = transcribe (modelFile(), mono);
    if (threadShouldExit()) { stage = Stage::idle; return; }
    if (stage == Stage::failed) return;
    { const juce::ScopedLock sl (lock); result = std::move (found); }
    stage = Stage::idle;
    triggerAsyncUpdate();
}

void Recognizer::handleAsyncUpdate()
{
    std::vector<TimedWord> r;
    { const juce::ScopedLock sl (lock); r.swap (result); }
    if (onDone) onDone (std::move (r));
}

std::vector<TimedWord> Recognizer::transcribe (const juce::File& model, const std::vector<float>& mono)
{
    std::vector<TimedWord> all;
    const auto chunks = words::makeChunks (words::findVoice (mono, 16000), mono, 16000, 27.0);
    if (chunks.empty()) return all;

    auto cp = whisper_context_default_params();
    cp.use_gpu = false;
    cp.flash_attn = false;             // word timing needs the attention weights
    cp.dtw_token_timestamps = true;
    cp.dtw_aheads_preset = WHISPER_AHEADS_LARGE_V3_TURBO;

    juce::FileInputStream in (model);  // our own loader: file names may be in Hebrew
    if (! in.openedOk()) { fail (he ("קובץ המודל לא נפתח")); return all; }
    whisper_model_loader loader {};
    loader.context = &in;
    loader.read = [] (void* c, void* dst, size_t n) -> size_t
    {
        auto* s = static_cast<juce::FileInputStream*> (c);
        size_t done = 0;
        while (done < n)
        {
            const int got = s->read (static_cast<char*> (dst) + done, (int) std::min<size_t> (n - done, 1u << 26));
            if (got <= 0) break;
            done += (size_t) got;
        }
        return done;
    };
    loader.eof = [] (void* c) { return static_cast<juce::FileInputStream*> (c)->isExhausted(); };
    loader.close = [] (void*) {};

    std::unique_ptr<whisper_context, decltype (&whisper_free)> ctx (whisper_init_with_params (&loader, cp), &whisper_free);
    if (ctx == nullptr)
    {
        fail (he ("אין מספיק זיכרון פנוי לזיהוי. סגרו תוכנות אחרות ונסו שוב"));
        return all;
    }
    stage = Stage::listening;

    struct Progress { Recognizer* self; size_t index, count; } prog { this, 0, chunks.size() };
    for (size_t c = 0; c < chunks.size() && ! threadShouldExit(); ++c)
    {
        prog.index = c;
        auto p = whisper_full_default_params (WHISPER_SAMPLING_BEAM_SEARCH);
        p.beam_search.beam_size = 5;
        p.language = "he";
        p.no_context = true;
        p.suppress_nst = true;
        p.token_timestamps = true;
        p.print_progress = p.print_realtime = p.print_timestamps = p.print_special = false;
        p.n_threads = juce::jlimit (1, 8, juce::SystemStats::getNumPhysicalCpus() - 1);
        p.progress_callback = [] (whisper_context*, whisper_state*, int pc, void* u)
        {
            auto* q = static_cast<Progress*> (u);
            q->self->progress = ((float) q->index + (float) pc / 100.0f) / (float) q->count;
        };
        p.progress_callback_user_data = &prog;
        p.abort_callback = [] (void* u) { return static_cast<Recognizer*> (u)->threadShouldExit(); };
        p.abort_callback_user_data = this;

        std::vector<float> piece (mono.begin() + chunks[c].begin, mono.begin() + chunks[c].end);
        piece.resize (std::max (piece.size() + 8000, (size_t) 24000), 0.0f);   // it needs over a second
        if (whisper_full (ctx.get(), p, piece.data(), (int) piece.size()) != 0)
        {
            if (! threadShouldExit()) fail (he ("הזיהוי נכשל באמצע. נסו שוב על קטע קצר יותר"));
            return all;
        }

        const double offset = chunks[c].begin / 16000.0;
        const auto eot = whisper_token_eot (ctx.get());
        for (int s = 0; s < whisper_full_n_segments (ctx.get()); ++s)
        {
            std::string bytes;           // Hebrew letters may be split between tokens
            double t0 = 0, t1 = 0;
            auto flush = [&]
            {
                const auto text = juce::String::fromUTF8 (bytes.data(), (int) bytes.size()).trim();
                if (words::normalise (text).isNotEmpty()) all.push_back ({ text, offset + t0, offset + t1, false });
                bytes.clear();
            };
            for (int t = 0; t < whisper_full_n_tokens (ctx.get(), s); ++t)
            {
                const auto d = whisper_full_get_token_data (ctx.get(), s, t);
                if (d.id >= eot) continue;
                const char* text = whisper_full_get_token_text (ctx.get(), s, t);
                if (text == nullptr || *text == 0) continue;
                auto a = whisper_full_get_token_dtw_t0 (ctx.get(), s, t), b = whisper_full_get_token_dtw_t1 (ctx.get(), s, t);
                if (a < 0 || b < a) { a = d.t0; b = d.t1; }
                if (*text == ' ' || bytes.empty()) { if (! bytes.empty()) flush(); t0 = (double) a / 100.0; }
                bytes += text;
                t1 = (double) b / 100.0;
            }
            if (! bytes.empty()) flush();
        }
    }
    words::tidyEnds (all, mono, 16000);
    words::breakLines (all);
    return all;
}
