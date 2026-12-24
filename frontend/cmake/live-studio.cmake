# Live production features: gallery, overlays, independent outputs,
# simultaneous streaming and scripture display.

# Built in a function so that whisper.cpp options do not leak into OBS.
function(_add_whisper)
  set(BUILD_SHARED_LIBS OFF)
  # Third-party code that is not free of MSVC warnings.
  set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
  set(WHISPER_BUILD_TESTS OFF)
  set(WHISPER_BUILD_EXAMPLES OFF)
  set(WHISPER_BUILD_SERVER OFF)
  # Do not depend on the CPU of the build machine, or on extra runtimes.
  set(GGML_NATIVE OFF)
  set(GGML_OPENMP OFF)
  set(GGML_CCACHE OFF)
  # The app recognises speech on the processor, which leaves the graphics to video.
  set(GGML_METAL OFF)
  # Needs macOS 13.3, while the app runs from 13.0. It is no help for the compressed models anyway.
  set(GGML_BLAS OFF)
  # whisper.cpp supports old CMake versions; without these its option() calls
  # discard the settings above.
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(CMAKE_POLICY_DEFAULT_CMP0069 NEW)
  # OBS sets "x64,version=<SDK>", which ggml does not recognise. It would then
  # use generic CPU code that is too slow for live listening.
  string(REGEX REPLACE ",.*$" "" CMAKE_GENERATOR_PLATFORM "${CMAKE_GENERATOR_PLATFORM}")
  add_subdirectory("${CMAKE_SOURCE_DIR}/deps/whisper.cpp" "${CMAKE_BINARY_DIR}/deps/whisper.cpp" EXCLUDE_FROM_ALL)
  # Xcode has the setting for the whole project, and only a target can differ from it.
  foreach(library IN ITEMS whisper ggml ggml-base ggml-cpu)
    if(XCODE AND TARGET ${library})
      set_target_properties(${library} PROPERTIES XCODE_ATTRIBUTE_GCC_TREAT_WARNINGS_AS_ERRORS NO)
    endif()
  endforeach()
endfunction()

if(NOT TARGET whisper)
  _add_whisper()
endif()

target_link_libraries(obs-studio PRIVATE whisper $<$<PLATFORM_ID:Windows>:bcrypt$<SEMICOLON>crypt32$<SEMICOLON>windowsapp>)

if(NOT WIN32)
  # Checks the signature of the plan. Windows has this built in.
  find_package(MbedTLS 3...<4 REQUIRED)
  target_link_libraries(obs-studio PRIVATE MbedTLS::mbedcrypto)
endif()

# The website that sells and checks plans, and the key it signs them with (its
# /api/key). Without them the app has no sign-in and nothing is held back.
set(LIVE_ACCOUNT_URL "" CACHE STRING "Address of the account website")
set(LIVE_ACCOUNT_KEY "" CACHE STRING "Public key of the account website")
if(LIVE_ACCOUNT_URL AND NOT LIVE_ACCOUNT_KEY MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "LIVE_ACCOUNT_URL also needs LIVE_ACCOUNT_KEY")
endif()
set_source_files_properties(
  live/Account.cpp
  PROPERTIES COMPILE_DEFINITIONS "LIVE_ACCOUNT_URL=\"${LIVE_ACCOUNT_URL}\";LIVE_ACCOUNT_KEY=\"${LIVE_ACCOUNT_KEY}\""
)

target_sources(
  obs-studio
  PRIVATE
    live/Account.cpp
    live/Account.hpp
    live/AlertsPage.cpp
    live/AssistantPage.cpp
    live/AssistantPage.hpp
    live/AlertsPage.hpp
    live/AlertStage.cpp
    live/AlertStage.hpp
    live/BiblePage.cpp
    live/BiblePage.hpp
    live/BibleShelf.cpp
    live/BibleShelf.hpp
    live/DockTitle.cpp
    live/DockTitle.hpp
    live/DocumentImport.cpp
    live/DocumentImport.hpp
    live/ExcerptsPage.cpp
    live/ExcerptsPage.hpp
    live/ListenPage.cpp
    live/ListenPage.hpp
    live/Options.cpp
    live/Options.hpp
    live/PhraseIndex.cpp
    live/PhraseIndex.hpp
    live/PhraseSplitter.cpp
    live/PhraseSplitter.hpp
    live/Presenter.cpp
    live/Presenter.hpp
    live/PresenterPanel.cpp
    live/PresenterPanel.hpp
    live/ServiceTimer.cpp
    live/ServiceTimer.hpp
    live/SettingsWindow.cpp
    live/SettingsWindow.hpp
    live/SlideTemplates.cpp
    live/SlideTemplates.hpp
    live/SlidesPage.cpp
    live/SlidesPage.hpp
    live/SongLibrary.cpp
    live/SongLibrary.hpp
    live/SongsPage.cpp
    live/SongsPage.hpp
    live/TimerPage.cpp
    live/TimerPage.hpp
    live/TimerStage.cpp
    live/TimerStage.hpp
    live/TopBar.cpp
    live/TopBar.hpp
    live/VersePicker.cpp
    live/VersePicker.hpp
    live/Widgets.cpp
    live/Widgets.hpp
    live/PaintedSource.hpp
    live/ControlPanel.cpp
    live/ControlPanel.hpp
    live/GalleryPanel.cpp
    live/GalleryPanel.hpp
    live/LiveEngine.cpp
    live/LiveEngine.hpp
    live/LiveOutputWindow.cpp
    live/LiveOutputWindow.hpp
    live/LiveStudio.cpp
    live/LiveStudio.hpp
    live/MultiStream.cpp
    live/MultiStream.hpp
    live/ScriptureLibrary.cpp
    live/ScriptureLibrary.hpp
    live/ScriptureSource.cpp
    live/ScriptureSource.hpp
    live/SpeechListener.cpp
    live/SpokenReferences.cpp
    live/SpokenReferences.hpp
    live/SpeechListener.hpp
    live/SpeechRecognizer.cpp
    live/SpeechRecognizer.hpp
    live/Transcript.cpp
    live/Transcript.hpp
)
