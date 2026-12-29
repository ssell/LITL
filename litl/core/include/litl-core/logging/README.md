# LITL Logger

The LITL Logger is an asynchronous logger implementation which supports logging from any thread to one or more sinks.

By default the logger provides two sinks: console and file. Custom sinks may be added via `litl::Logger::addSink`.

## Usage

Prior to first use, the Logger needs to be initialized. This is done automatically when creating `Engine`.

    litl::Logger::initialize(...)

Once initialized, messages can be logged as any of the following severity levels. In order of ascending priority:

* Trace
* Debug
* Info
* Warning
* Error
* Critical

Messages may be filtered out based on severity via the `LITL_LOG_LEVEL` macro.

    #include "litl-core/logging/logLevel.hpp"
    #define LITL_LOG_LEVEL LITL_LOG_LEVEL_INFO
    #include "litl-core/logging/logging.hpp"

This will prevent any messages below Info severity (Trace and Debug) from being processed.

Messages are logged either directly or via convenience forwarding functions:

    litl::Logger::error("Response returned error code: ", errorCode, ". Message: ", errorMessage);

    // or 

    litl::logError("Response returned error code: ", errorCode, ". Message: ", errorMessage);

Additionally a message may be logged along with capturing it's source file and line number. While this may be useful for error/critical error messages it is generally not recommended due to the inherit downsides associated with macro-based utilities.

    LITL_LOG_CRITICAL_CAPTURE("Something really bad happened!");
    --> "Something really bad happened! [/path/to/source.cpp@55]"

## Design

While message formatting occurs on the calling thread, the rest of the process is handled on dedicated worker threads to avoid any blocking to other threads that may be caused by an influx of messages and/or slowdowns in the various sinks.

The main `LogProcessor` runs on it's own thread and is fed messages via a Multiple-Producers Single-Consumer (MPSC) concurrent queue (`litl::Containers::ConcurrentQueue`). When the processor dequeues a message it then hands it off to each instance of `LoggingSink`.

Each sink, like the primary processor, runs on its own thread and is fed by its own `ConcurrentQueue`. As the sinks operate on independent threads, any slowness they may encounter does not affect any other processes - logging or otherwise. The queues are not limited in size, so a slow sink falls behind instead of losing messages.

### Shutdown

`litl::Logger::shutdown()` blocks until every message logged so far has been processed by every sink. `Engine` calls it, and it also happens automatically on a normal exit. A fatal assert calls it before aborting, so that its message is not lost. Messages that are still queued when the program crashes in any other way are lost.

Messages logged after the shutdown are ignored, unless the logger is initialized again.

### Custom sinks

Derive from `LoggingSink`, implement `processMessage` (which is called on the thread of the sink), and pass a new instance to `addSink`. The logger takes ownership of it.

                                                                                                ┌ Thread B
                                                                             ┌────────────┐    ┌┴─────────────────┐
    ┌──────────┐                                                         ┌──>│ MPSC Queue │───>│ Sink 0 (Console) │
    │ Thread 0 │──┐                                                      │   └────────────┘    └──────────────────┘
    └──────────┘  │                                    ┌ Thread A        │                      ┌ Thread C
    ┌──────────┐  │   ┌────────┐    ┌────────────┐    ┌┴──────────────┐  │   ┌────────────┐    ┌┴─────────────────┐
    │ Thread 1 │──┼──>│ Logger │───>│ MPSC Queue │───>│ Log Processor |──┼──>│ MPSC Queue │───>│ Sink 1 (File)    │
    └──────────┘  │   └────────┘    └────────────┘    └───────────────┘  │   └────────────┘    └──────────────────┘
    ┌──────────┐  │                                                      │                      ┌ Thread D
    │ Thread 2 │──┘                                                      │   ┌────────────┐    ┌┴─────────────────┐
    └──────────┘                                                         └──>│ MPSC Queue │───>│ Sink N           │
                                                                             └────────────┘    └──────────────────┘