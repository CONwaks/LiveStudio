# LiveStudio in the Microsoft Store

## Before you can submit

1. A Microsoft Store **company account** for ConsoftRix Ltd (free; needs a company email address and business documents or a D-U-N-S number).
2. The website online at https://livestudio.consoftrix.com. Microsoft's testers open it, and sign-in and plans need it.
3. In Partner Center, choose *New product*, *MSIX or PWA app*, and reserve the name **LiveStudio**. If the name is taken, another one is
   needed, and `DisplayName` in `store.ps1` must be changed to it.
4. Open *Product identity* there and make the real package with exactly those three values:

       powershell -ExecutionPolicy Bypass -File build-aux\live-studio\store.ps1 -Out <folder> -Name "<Package/Identity/Name>" -Publisher "<Package/Identity/Publisher>" -PublisherName "<Package/Properties/PublisherDisplayName>"

   Run `package.ps1` before it when the program changed. A file with `test` in its name cannot be submitted.
   Every new submission needs a higher version, which is the first three numbers of `-Version`.

## What to fill in

- **Category**: Photo & video, or Music. **Price**: free. Declare that the app sells digital items with its own payment system.
- **Privacy policy**: https://livestudio.consoftrix.com/legal/privacy
- **Screenshots**: at least one, better four or more, 1366 x 768 or larger, PNG. Use only your own pictures, songs and text in them.
- **System requirements**: Windows 10 version 1809 or newer, 64-bit, 8 GB memory; microphone and camera optional.

**Short description**

> Live production, recording and streaming for churches and events.

**Description**

> LiveStudio puts your whole live production in one window: scenes, cameras, screens, overlays, sound, recording and streaming.
>
> Free: build scenes, mix sound, record, use an overlay and stream to one platform.
>
> With a plan from our website:
> - Silver adds the Worship Desk: Bible verses, songs, slides, excerpts, a service timer and scrolling alerts.
> - Gold adds listening: LiveStudio writes a transcript and finds verses and songs as they are spoken or sung. Speech is recognised on your own computer.
> - Diamond adds listening in Yoruba, Igbo and Hausa, and streaming to as many platforms as you like.
>
> LiveStudio is free software under the GNU General Public License, version 2 or later, and is based on OBS Studio. It is not made or endorsed by
> the OBS Project. The source code is on our website.

**Notes for certification** (also the reason for `runFullTrust`)

> LiveStudio is a desktop program for live video, based on the open source program OBS Studio. It needs runFullTrust because it is a Win32 program
> that captures screens, windows, games and capture devices, encodes video with the graphics card, and loads its own plugins.
> Microphone and camera are used only for the sources the user adds. Plans are bought on our website and unlocked by signing in.
> Test account with every feature: (name and password of an account made only for the testers, with a Diamond plan)
> The Worship Desk is the panel on the right. Sign in with the button "I have a plan: sign in" there.

Make that test account on the public website just before submitting. Do not use an administrator account, and do not write its password in this file.

## What is different in the Store version

- **No virtual camera.** It has to be set up by an administrator in a normal folder. Use the installer from the website for it.
- **Games that use Vulkan** may not appear in Game Capture, because the Store keeps the needed setting inside the app. Use Display Capture.
- **Settings.** If LiveStudio from the website was used on the computer before, both versions share its settings, and uninstalling the Store version
  leaves them there (tested). Otherwise Windows keeps the settings inside the Store app and should delete them when it is uninstalled: scenes, songs,
  Bibles and added templates. Recordings stay. Export scenes first.
- **Menu entries that open the settings folder** can show an empty or missing folder, because Windows keeps it somewhere else for Store apps.
- Updates come from the Store.

## Trying it before submitting

The package is not signed, so Windows does not install it by double-clicking. With *Developer Mode* on (Settings, System, For developers), register the
prepared files, and remove them afterwards:

    Add-AppxPackage -Register "$env:TEMP\live-studio-store\files\AppxManifest.xml"
    Get-AppxPackage ConsoftRix.LiveStudio.Test | Remove-AppxPackage

Turn Developer Mode off again when the test is done.

Tested this way on Windows 11: installing, starting, closing, removing, a recording with a web page and screen capture. Not tested: cameras,
microphones, streaming, capturing games, listening, and signing in, which needs the website online.
