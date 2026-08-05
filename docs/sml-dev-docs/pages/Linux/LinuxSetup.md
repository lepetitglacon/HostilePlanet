# Linux Modding Environment Setup

Although Satisfactory does not have official Linux support,
and Unreal Engine typically prioritizes Windows for development,
significant community efforts have resulted in a mostly stable Linux development environment for Satisfactory modding.

> **❗ IMPORTANT**
>
> Are you a ***Windows user***?
> These directions cover setting up the modding environment on a Linux machine.
> If you are on Windows, follow the [standard modding setup guide](../BeginnersGuide/dependencies.md).

## Word of Caution

As Linux systems often have unique setups, expect to have to face some undocumented complications
and [join the Discord to seek setup assistance](https://discord.ficsit.app/).

These directions ***are not intended to fully replace the normal Getting Started guide*** -
we highly encourage you to read each section’s corresponding Windows setup step as well
to get a better understanding of how the modding environment works,
and troubleshoot issues that may arise during Linux setup as well.

Sections will have blocks like this one pointing out the corresponding Windows setup direction step(s),
or directing you to another point on the page.
Sometimes reading the corresponding Windows step is required to get information/links to proceed, so don’t skip them.

## Prerequisites

Before we can begin, we must install the following packages with our distro’s package manager.
On Debian-based systems such as Ubuntu, this would be `apt install`, or `dnf install` on Fedora.

* `git` (For version control)
* `msitools` (For `msiextract`, used by `vsdownload.py` of msvc-wine)
* `tar` and `zstd` (For decompressing the engine archive)
* `dos2unix` (For the Wwise patches, used by the SML project)
* `wine` (Needed to build Alpakit Win64 targets and open the Wwise Authoring application)

For example, on Fedora this would be:

```bash
dnf install git msitools tar zstd dos2unix wine
```

## Engine Setup

Now we can begin setting up our custom version of Unreal Engine.

### Download MSVC

First, we must install MSVC using msvc-wine.

Copy and paste this into your terminal, but be sure to first swap `<msvc_install_dir>` to the directory where you want to install MSVC, then run it.
This will automatically clone the msvc-wine repository and use it to download the correct version of MSVC for the editor to use.

```bash
git clone --branch ue-patches https://github.com/mircearoata/msvc-wine.git

cd msvc-wine

./vsdownload.py --accept-license --dest "<msvc_install_dir>" --msvc-version "17.8" --sdk-version "10.0.22621" --channel "release.ltsc.17.8"

./install.sh "<msvc_install_dir>"
```

Next, you’ll need to edit either `/etc/environment` or `~/.profile` with a tool such as Neovim, to set the `UE_WINE_MSVC` environment variable.

For example: `UE_WINE_MSVC="<msvc_install_dir>"` (make sure to surround the directory in quotes)

Then you may need to log out and back in, or restart your PC for the change to take effect.

Corresponding Windows step: [Visual Studio](../BeginnersGuide/dependencies.md#_visual_studio)

### Download the engine

First, follow the standard setup directions to get access to the custom engine.

[Steps to get engine access ➡](../BeginnersGuide/dependencies.md#CustomEngine)

Once you have access, you can install the engine in one of two ways:
Either build it from source, or download an already built archive from our GitHub releases.

#### From Source

A source build can take at least 2-3 hours depending on your hardware
and will consume a boatload of disk space.

[Repository link to clone ➡](../BeginnersGuide/dependencies.md#_download_the_custom_engine)

The tag from the release mentioned here will tell you what to switch to after you clone the repository.

#### Download an archive

[Release link to download ➡](../BeginnersGuide/dependencies.md#_download_the_custom_engine)

Download each of the `UnrealEngine-CSS-Editor-Linux.tar.zst.*` files.

> **📌 NOTE**
>
> You do NOT have to download the `UnrealEngine-CSS-Editor-Linux-Debug.tar.zst.*` files. Only the non-debug ones.

Once those are done downloading, create a folder called `UnrealEngineCSS` or similar, and move the archives into it.
Then run the command below to extract them:

```bash
cat UnrealEngine-CSS-Editor-Linux.tar.zst.* | zstd -d | tar -xf -
```

### Register the engine

Register the engine to your system by running this command,
replacing `<ue_dir>` with the path to your engine installation:

```bash
<ue_dir>/Engine/Binaries/Linux/UnrealVersionSelector -register -unattended
```

## Project Setup

The Starter Project is a custom Unreal Engine project we distribute
that includes modding tools and game headers/stubs.

### Starter Project Download

Clone or download the starter project.

[Obtain the Starter Project ➡](../BeginnersGuide/StarterProject/ObtainStarterProject.md)

### wwise-cli Assisted Wwise Installation

Download the latest build of wwise-cli from https://github.com/mircearoata/wwise-cli/releases/latest.

Run this command in your terminal to download the required version of Wwise:

```bash
./wwise-cli download --sdk-version "2023.1.14.8770" --filter Packages=SDK --filter DeploymentPlatforms=Windows_vc160 --filter DeploymentPlatforms=Windows_vc170 --filter DeploymentPlatforms=Linux --filter DeploymentPlatforms= --filter Packages=Authoring
```

When that’s done, run this command to integrate it into the starter project, replacing `<project_dir>` with the path to your project:

Note the intentional difference between the sdk and integration versions.

```bash
./wwise-cli integrate-ue --integration-version "2023.1.14.3555" --project "<project_dir>/FactoryGame.uproject"
```

Corresponding Windows steps:

* [Download the Audiokinetic Launcher](../BeginnersGuide/dependencies.md#_wwise)
* [Integrate Wwise with the Project](../BeginnersGuide/project_setup.md#_setting_up_wwise)

### Wwise Project Generation

Next, we need to open the Wwise authoring application to generate the Wwise project.

Run this command to open the Wwise Authoring application.

```bash
wine ~/.cache/wwise-cli/wwise/2023.1.14.8770/Authoring/x64/Release/bin/Wwise.exe
```

In the bottom left, click `New`.
Set the project name to `SatisfactoryModLoader_WwiseProject`, and the location to the root of your project folder.

![Create Wwise Project](https://docs.ficsit.app/satisfactory-modding/latest/_images/wwise-create-project-linux.png)

If you get a pop-up saying `No valid license key found. Wwise will run in Trial mode.`,
you can ignore it and click `Close` in the bottom right.

### Sound Bank Generation

Find the "Project Explorer" tab in the Wwise editor (left sidebar)
and select the `SoundBanks` sub-tab.
Right-click on the top level folder and click `Generate Soundbank(s) for all platforms`.

![Generate Wwise Soundbanks](https://docs.ficsit.app/satisfactory-modding/latest/_images/Wwise_Soundbank_Generate.png)

A pop-up should open stating "Completed with message(s)".
Click the `Close` button in the bottom right.

Corresponding Windows step: [Generate Sound Banks](https://docs.ficsit.app/satisfactory-modding/latest//Development/BeginnersGuide/project_setup.html#Wwise_GenerateBanks)

### IDE setup

Now we must set up our IDE for building the starter project, and for developing with C++.
Since Visual Studio isn’t available for Linux, you can instead use Rider or VS Code.

[Rider steps ➡](#Rider)
[VS Code steps ➡](#VSCode)

Corresponding Windows step: [Generate Visual Studio Files](../BeginnersGuide/project_setup.md#_generate_visual_studio_files)

#### Rider

There are two methods to open the project in Rider. Uproject is preferred, but Solution + Makefile is also available if you need it for a specific reason.

##### Uproject

Due to a bug with Rider, you’ll need to install a plugin in order to see the `Mods` folder when opening the Uproject file.
Open the Settings window and find the "Plugins" page, then search the marketplace for
[`Unreal Project Model Mods Fix`](https://plugins.jetbrains.com/plugin/29974-unreal-project-model-mods-fix) by Archengius and install it.
Restart the IDE if prompted.

You may encounter an error where the project model definition files fail to generate.

![Failed to generate project model](https://docs.ficsit.app/satisfactory-modding/latest/_images/FailedToGenerateProjectModel.png)

In order to fix it so you can edit C++ code, you need to open your file manager to
`<ue_dir>/Engine/Source/Programs/` and delete the `LiveLinkHub` directory.

To avoid redundant compilation jobs every time you try to package a mod, you need to download these two files:

https://github.com/satisfactorymodding/UnrealEngine/blob/5.6.1-CSS/Engine/Build/BatchFiles/BuildUBT.sh

and

https://github.com/satisfactorymodding/UnrealEngine/blob/5.6.1-CSS/Engine/Build/BatchFiles/DotnetDepends.sh

and place them in `<ue_dir>/Engine/Build/BatchFiles/`.
Ensure they can be executed by running:

```bash
chmod +x BuildUBT.sh DotnetDepends.sh
```

Then, in your preferred text editor, open:

`<ue_dir>/Engine/Source/Programs/UnrealBuildTool/Configuration/UEBuildTarget.cs`

and comment out lines 2474 through 2482 like this:

```cs
// GlobalSingleInstanceMutex? mutex = null;
// if (Rules.BuildEnvironment == TargetBuildEnvironment.Shared)
// {
//	 string MutexName = GlobalSingleInstanceMutex.GetUniqueMutexForPath("UnrealBuildTool_CreateCompileEnvironmentForProjectFiles", Unreal.EngineDirectory);
//	 mutex = new GlobalSingleInstanceMutex(MutexName, true);
// }
//
// CreateSharedPCHInstances(Rules, TargetToolChain, Binaries, GlobalCompileEnvironment, new NullActionGraphBuilder(Logger), Logger);
// mutex?.Dispose();
```

Now, run:

```bash
bash <ue_dir>/Engine/Build/BatchFiles/BuildUBT.sh
```

Once that’s complete, you can move on to the compilation steps.

[Proceed to project compilation steps ➡](#Compile)

##### Makefile

The other method is to generate a Visual Studio Solution and Makefile to build the project.

Run the following commands, replacing `<ue_dir>` and `<project_dir>` with the respective paths.

To generate the VS Solution:

```bash
<ue_dir>/Engine/Build/BatchFiles/Linux/Build.sh -projectfiles -project="<project_dir>/FactoryGame.uproject" -game -2022
```

To create a Makefile:

```bash
<ue_dir>/Engine/Build/BatchFiles/Linux/Build.sh -projectfiles -project="<project_dir>/FactoryGame.uproject" -game -Makefile
```

Open the `FactoryGame.sln` file in Rider.
In the Rider settings, under `Toolset and Build`, make sure `.NET CLI executable path` is set to `<ue_dir>/Engine/Binaries/ThirdParty/DotNet/8.0.300/linux/dotnet`

Then to build it, run `make FactoryEditor` or any of the other targets.

[Proceed to project compilation steps ➡](#Compile)

#### VS Code

To generate a code-workspace file, run the following command, replacing `<ue_dir>` and `<project_dir>` with the respective paths.

```bash
<ue_dir>/Engine/Build/BatchFiles/Linux/Build.sh -projectfiles -project="<project_dir>/FactoryGame.uproject" -game -VSCode
```

Open the `.code-workspace` file, ***not*** the folder.
In the workspace settings, add `<ue_dir>/Engine/Binaries/ThirdParty/DotNet/8.0.300/linux` to `omnisharp.dotNetCliPaths`

##### IntelliSense

To support IntelliSense, first generate the Clang Data Base by running the following command, replacing `<ue_dir>` and `<project_dir>` with the respective paths.

```bash
<ue_dir>/Engine/Build/BatchFiles/RunUBT.sh FactoryEditor Linux Development "<project_dir>/FactoryGame.uproject" -Compiler=Clang -mode=GenerateClangDataBase
```

The generated file will be created in the `<ue_dir>`, you’ll need to move it into the `.vscode` directory of the `project_dir`.

```bash
mv <ue_dir>/compile_commands.json "<project_dir>/.vscode/compile_commands.json"
```

Next, create the `.vscode/c_cpp_properties.json` like so:

```json
{
  "configurations": [
    {
      "name": "FactoryEditor Editor Linux Development (FactoryGame)",
      "cStandard": "c17",
      "cppStandard": "c++20",
      "intelliSenseMode": "clang-x64",
      "compileCommands": [
        "${workspaceFolder}/.vscode/compile_commands.json"
      ]
    }
  ],
  "version": 4
}
```

##### Exclude Files

Excluding unnecessary files can improve editor performance.

Example `.vscode/settings.json` file. You’ll need to replace `<ue_dir>` with the respective path.

```json
{
  "files.watcherExclude": {
    "**/.git/objects/**": true,
    "**/Binaries/**": true,
    "**/DerivedDataCache/**": true,
    "**/Intermediate/**": true,
    "**/Saved/**": true,
    "<ue_dir>/Engine/Binaries/**": true,
    "<ue_dir>/Engine/Content/**": true,
    "<ue_dir>/Engine/DerivedDataCache/**": true,
    "<ue_dir>/Engine/Intermediate/**": true,
    "<ue_dir>/Engine/Saved/**": true,
    "<ue_dir>/Engine/Plugins/**/Binaries/**": true,
    "<ue_dir>/Engine/Plugins/**/Intermediate/**": true,
    "<ue_dir>/FeaturePacks/**": true,
    "<ue_dir>/Templates/**": true
  },
  "files.exclude": {
    "**/.git": true,
    "<ue_dir>/Engine/Binaries": true,
    "<ue_dir>/Engine/Content": true,
    "<ue_dir>/Engine/DerivedDataCache": true,
    "<ue_dir>/Engine/Intermediate": true,
    "<ue_dir>/Engine/Saved": true,
    "<ue_dir>/FeaturePacks": true,
    "<ue_dir>/Templates": true
  },
  "C_Cpp.files.exclude": {
    "**/Binaries/**": true,
    "**/DerivedDataCache/**": true,
    "**/Saved/**": true,
    "<ue_dir>/Engine/Binaries/**": true,
    "<ue_dir>/Engine/Content/**": true,
    "<ue_dir>/Engine/DerivedDataCache/**": true,
    "<ue_dir>/Engine/Intermediate/**": true,
    "<ue_dir>/Engine/Saved/**": true,
    "<ue_dir>/Engine/Shaders/**": true,
    "<ue_dir>/FeaturePacks/**": true,
    "<ue_dir>/Templates/**": true
  },
  "search.exclude": {
    "**/Binaries": true,
    "**/DerivedDataCache": true,
    "**/Intermediate": true,
    "**/Saved": true,
    "<ue_dir>/Engine/Content/**": true,
    "<ue_dir>/FeaturePacks/**": true,
    "<ue_dir>/Templates/**": true
  }
}
```

[Proceed to project compilation steps ➡](#Compile)

### Other

For other IDEs (not tested by us),
you can check the
[engine UBT GenerateProjectFilesMode class implementation](https://github.com/satisfactorymodding/UnrealEngine/blob/5.6.1-CSS/Engine/Source/Programs/UnrealBuildTool/Modes/GenerateProjectFilesMode.cs#L26-L38)
to discover command line options used for various other IDEs.

[Proceed to project compilation steps ➡](#Compile)

## Compile the project

* For Rider, select `Development`, `Editor`, `Linux`, and then click the build button in the top right.
* For VS Code, press `Ctrl + Shift + P`, then select `Run Task`, then `FactoryEditor Linux Development Build`

Then wait for the build to complete.

Corresponding Windows step: [Project Compilation](../BeginnersGuide/project_setup.md#_project_compilation)

## Open the editor

If everything above was done correctly, you may now open the `FactoryGame.uproject` file in your Starter Project to launch the Unreal Editor.

### Assign Generated Sound Banks Paths

You should get a pop-up saying "GeneratedSoundBanks folder does not seem to be set" once you get into the editor.
This is expected because the wwise-cli does not create a project automatically.

[Follow the Unreal Editor steps for setting the paths ➡](../BeginnersGuide/project_setup.md#_generatedsoundbanks_folder_does_not_seem_to_be_set)

## Satisfactory Mod Manager

Satisfactory Mod Manager is used to install other published mods for testing purposes.
Although not required to proceed, we advise installing now to be prepared for future work.
We provide native Linux builds as documented in the
[SMM installation guide](https://docs.ficsit.app/satisfactory-modding/latest/ForUsers/SatisfactoryModManager.html#Install_Linux).

## Next Steps

You should now be able to proceed with the rest of the Getting Started Guide.

[Continue with the normal Getting Started Guide ➡](../BeginnersGuide/project_setup.md#_open_unreal_editor)
