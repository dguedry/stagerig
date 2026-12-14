#include "TabEngine.h"

extern "C" {
#include "quickjs.h"
}

#include <chrono>
#include <mutex>

namespace perf
{

namespace
{
    using Clock = std::chrono::steady_clock;

    int tooLong (JSRuntime*, void* until)
    {
        return Clock::now() > *static_cast<Clock::time_point*> (until) ? 1 : 0;
    }

    // What went wrong, as the script engine tells it, with the line it happened on.
    std::string whatWasThrown (JSContext* ctx)
    {
        std::string text = "The tab could not be read";
        JSValue thrown = JS_GetException (ctx);
        if (const char* s = JS_ToCString (ctx, thrown))
        {
            if (*s != 0) text = s;
            JS_FreeCString (ctx, s);
        }
        JS_FreeValue (ctx, thrown);
        return text;
    }

    bool run (JSContext* ctx, const std::string& script, const char* name, std::string& error)
    {
        // std::string keeps a zero after its last character, which the engine asks for.
        JSValue v = JS_Eval (ctx, script.c_str(), script.size(), name, JS_EVAL_TYPE_GLOBAL);
        const bool ok = ! JS_IsException (v);
        if (! ok) error = whatWasThrown (ctx);
        JS_FreeValue (ctx, v);
        return ok;
    }
}

std::string runTabScript (const std::string& before, const std::string& library, const std::string& after,
                          const std::string& file, const std::string& options, std::string& error)
{
    static std::mutex one;
    const std::lock_guard<std::mutex> lock (one);

    error.clear();
    std::string result;

    JSRuntime* rt = JS_NewRuntime();
    if (rt == nullptr) { error = "The script engine could not start"; return {}; }
    JS_SetMemoryLimit (rt, (size_t) 768 * 1024 * 1024);
    JS_SetMaxStackSize (rt, (size_t) 4 * 1024 * 1024);
    auto until = Clock::now() + std::chrono::seconds (30);
    JS_SetInterruptHandler (rt, tooLong, &until);

    if (JSContext* ctx = JS_NewContext (rt))
    {
        if (run (ctx, before, "driver.js", error) && run (ctx, library, "alphaTab.js", error) && run (ctx, after, "driver.js", error))
        {
            JSValue global = JS_GetGlobalObject (ctx);
            JSValue draw = JS_GetPropertyStr (ctx, global, "stagerigTab");
            JSValue args[2] = { JS_NewArrayBufferCopy (ctx, reinterpret_cast<const uint8_t*> (file.data()), file.size()),
                                JS_NewStringLen (ctx, options.data(), options.size()) };
            JSValue answer = JS_Call (ctx, draw, global, 2, args);
            if (JS_IsException (answer))
            {
                error = Clock::now() > until ? std::string ("The tab took too long to draw") : whatWasThrown (ctx);
            }
            else
            {
                size_t n = 0;
                if (const char* s = JS_ToCStringLen (ctx, &n, answer))
                {
                    result.assign (s, n);
                    JS_FreeCString (ctx, s);
                }
                if (result.empty()) error = "The tab came back empty";
            }
            JS_FreeValue (ctx, answer);
            JS_FreeValue (ctx, args[0]);
            JS_FreeValue (ctx, args[1]);
            JS_FreeValue (ctx, draw);
            JS_FreeValue (ctx, global);
        }
        JS_FreeContext (ctx);
    }
    else error = "The script engine could not start";

    JS_FreeRuntime (rt);
    if (! error.empty()) result.clear();
    return result;
}

} // namespace perf
