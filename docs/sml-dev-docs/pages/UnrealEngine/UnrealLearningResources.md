# Unreal Learning Resources

Although this documentation site covers many aspects of modding Satisfactory,
there is a lot of core Unreal Engine knowledge that you must acquire on your own from other tutorials.
This page contains a list of some of those other tutorials.

Entries with a 📖 are primarily written, 📽 have a video component, and ⭐ are the ones we find especially useful and informative.

## Disclaimer: Satisfactory Could Be Different

Because Satisfactory is an established Unreal Engine game with its own systems,
there are a lot of Unreal Engine systems you don’t need to worry about
Coffee Stain has already implemented them.

Furthemore, some Unreal concepts do not carry over to Satisfactory because
Coffee Stain has implemented their own systems instead.
The most obvious example of this are machines and the lightweight buildable system -
any buildings you create should use the optimized systems provided by Coffee Stain
wherever possible instead of trying to implement your own.

Some tutorials can’t be followed in the Satisfactory Unreal project because
they rely on Play-in-Editor (PIE) functionality that the project lacks code for.
You’ll have to install a separate copy of Unreal Engine 5 and create a separate project to follow those.

Keep this in mind as you follow other tutorials.

## Using the Unreal Editor

* ⭐📖 [Unreal Engine Terminology](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-terminology?application_version=5.6) - 
  A glossary of common Unreal Engine terms you may encounter in other tutorials.
* ⭐📖 [Reference Viewer](https://dev.epicgames.com/documentation/unreal-engine/reference-viewer-in-unreal-engine?application_version=5.6) -
  Using the Reference Viewer to see what assets reference a given asset, and what other assets are referenced by it.
* 📖 [Property Matrix](https://dev.epicgames.com/documentation/unreal-engine/property-matrix-in-unreal-engine?application_version=5.6) -
  Quickly viewing or editing the properties of multiple assets at once using the Property Matrix.
* 📖 [Global Asset Picker](https://dev.epicgames.com/documentation/unreal-engine/global-asset-picker-in-unreal-engine?application_version=5.6) -
  Quickly opening an asset you already know the name of using the Global Asset Picker.

## Blueprint Scripting

* ⭐📖 [Introduction to Blueprints](https://dev.epicgames.com/documentation/unreal-engine/introduction-to-blueprints-visual-scripting-in-unreal-engine?application_version=5.6) -
  A very high-level overview of what Blueprints are and what they can do.
  Links to other pages with more information about specific features.
  * 📖 [Basic Scripting with Blueprints](https://dev.epicgames.com/documentation/unreal-engine/basic-scripting-with-blueprints-in-unreal-engine?application_version=5.6) -
        Brief introduction to blueprint variables and event graphs
  * 📖 [Blueprints Visual Scripting Overview](https://dev.epicgames.com/documentation/unreal-engine/overview-of-blueprints-visual-scripting-in-unreal-engine?application_version=5.6) -
        Breaks down the anatomy of a Blueprint and the different types of Blueprints available.
  * ⭐📖 [Blueprint Editor: Graph Editor](https://dev.epicgames.com/documentation/unreal-engine/graph-editor-for-the-blueprints-visual-scripting-editor-in-unreal-engine?application_version=5.6) -
    Information on the Blueprint graph editor interface and the available interactions/keybinds.
* ⭐📖 [Blueprint Foundations](https://dev.epicgames.com/documentation/unreal-engine/blueprint-foundations?application_version=5.6) - 
  Goes into more detail than "Introduction to Blueprints" and showcases how to use some of the editor features to edit them.
* ⭐📖 [Blueprints Workflows](https://dev.epicgames.com/documentation/unreal-engine/blueprint-workflows-in-unreal-engine?application_version=5.6) -
  Links to walkthroughs of accomplishing various tasks in the Blueprint scripting editor.
  Note that the page currently duplicates all available tutorials in each complexity heading.
* 📖 [Blueprint Search](https://dev.epicgames.com/documentation/unreal-engine/searching-in-blueprints-in-unreal-engine?application_version=5.6)
  How to use the Blueprint editor’s search functionality.
* 📖 [Anatomy of a Blueprint : Graphs](https://dev.epicgames.com/documentation/unreal-engine/graphs-in-unreal-engine?application_version=5.6) -
  Overview of the different kinds of blueprint graphs with links to additional information.

## Unreal C++ 

* ⭐📖📽 [Blueprints vs. C++: How They Fit Together and Why You Should Use Both](https://www.youtube.com/watch?v=VMZftEVDuCE)- 
  Excellent overview of how a project using both Blueprints and C++ can best leverage the strengths of both.
* 📖 ['Programming with C++ in Unreal Engine' section](https://dev.epicgames.com/documentation/unreal-engine/programming-with-cplusplus-in-unreal-engine?application_version=5.6) -
  Epic’s primary C++ documentation hub containing many other articles.
  * ⭐📖 [Unreal Engine C++ Quick Start](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-cpp-quick-start?application_version=5.6) -
    Epic’s introductory tutorial for creating an actor in exclusively C++. It’s a cube that bobs up and down in the game level.
  * ⭐📖 [Coding Standard for Unreal Engine](https://dev.epicgames.com/documentation/unreal-engine/epic-cplusplus-coding-standard-for-unreal-engine?application_version=5.6) -
    Important details and conventions to be aware of when reading and writing C++ code for Unreal Engine.
    Notable points include an explanation of the T/U/A/F/I/E prefixes for names.
  * ⭐📖 [Containers in Unreal Engine](https://dev.epicgames.com/documentation/unreal-engine/containers-in-unreal-engine?application_version=5.6) -
    Information on and code examples of using the three most common container classes in Unreal - TArray, TMap, and TSet.
  * 📖 ['Unreal Engine Reflection System' section](https://dev.epicgames.com/documentation/unreal-engine/reflection-system-in-unreal-engine?application_version=5.6) -
    Details many Unreal core constructs and macros (UObject, UProperty, etc.) backed by the reflection system that enable Unreal’s editor and memory management features.
  * 📖 [Variables, Timers, and Events](https://dev.epicgames.com/documentation/unreal-engine/quick-start-guide-to-variables-timers-and-events-in-unreal-engine-cpp?application_version=5.6) -
    Working with timers and latent actions is generally easier in blueprint, but is possible in C++ as well.
* 📽 [The Unreal Engine Game Framework: From int main() to BeginPlay](https://www.youtube.com/watch?v=IaU2Hue-ApI) -
  A high-level tour of what Unreal is doing under the hood when you run a game.
* ⭐📖 [Unreal Garden (previously ben🌱ui)](https://unreal-garden.com/) -
  Community-ran documentation site with information on various topics, notable of which is extensive information on Unreal Metadata Specifiers.
  * 📖 [All UCLASS Specifiers](https://unreal-garden.com/docs/uclass/)
  * 📖 [All UFUNCTION Specifiers](https://unreal-garden.com/docs/ufunction/)
  * 📖 [All UPROPERTY Specifiers](https://unreal-garden.com/docs/uproperty/)

## General

* 📽 [Unreal Sensei: Unreal Engine 5 Beginner Tutorial - UE5 Starter Course](https://www.youtube.com/watch?v=k-zMkzmduqI) -
  A walkthrough of creating an Unreal landscape level from scratch.
  Note that this tutorial will cover a lot of concepts and systems that Satisfactory already does for you.
* 📖📽 [Learn Unreal Engine Portal](https://dev.epicgames.com/community/unreal-engine/learning) - 
  Collection of learning resources created by Epic Games and the Unreal developer community.
* 📽 [Alex Forsythe](https://www.youtube.com/c/AlexForsythe) -
  YouTube channel that explains Unreal Engine systems and concepts (both Blueprint and C++) in an approachable way,
  including replication.
* 📽 [Mathew Wadstein](https://www.youtube.com/channel/UCOVfF7PfLbRdVEm0hONTrNQ) -
  YouTube channel with short, focused videos on specific Unreal Engine concepts.
* 📽 [Tinkr Academy/Virtus Learning Hub](https://www.youtube.com/channel/UCz-eYJAUgSE-mqzKtit7m9g)
  YouTube channel with beginner-focused general Unreal tutorials and walkthroughs.
