# Getting Started

In this section, we will cover a variety of topics about making models and visuals for Satisfactory mods.
It is essential you have a modding environment and working mod to test you changes. If you don’t, go and follow the [Beginners Guide](../BeginnersGuide/index.md).

## Basic Theories

While we’re not going to teach you how to model, that’s too big of a concept to fit in these docs, but if you’re just getting started try some intro to Blender tutorials before continuing further.

Even if you do know how to model there may be some concepts/processes the game is using you might want to lookup/practice. Below is a list of some major technologies or techniques you should at least be aware of.

* 

  * **Weighted Vertex Normals**\
    Save triangles and make you mesh look good. Very important for mechanical or hard surface models.
    Used extensively on all buildable objects.
    * 
          [Vertex Normals and/with Modifiers(Youtube)](https://www.youtube.com/watch?v=sqGFhiP-2mc)
    * 
          [Vertex Normals and Game Engines(Youtube)](https://www.youtube.com/watch?v=DgEBfdYD7aE)
* 

  * **PBR Materials**\
    Use a collection of textures together to better represent metal vs plastic vs rock etc.
    There’s many tools to help create PBR textures like Substance or Quixel.
    [Indepth Article](https://www.adobe.com/learn/substance-3d-designer/web/the-pbr-guide-part-1)
* 

  * **Texture Atlases**\
    Helps understand the painting system (which allows you to change factory colours) and allows you to use decals on your models.
    [Tutorial Article](https://web.archive.org/web/20200101133356/https://blog.immersed.team/texture-atlasing-an-inside-look-at-optimizing-3d-worlds-8a07145856d7?gi=9b479f256ecc)
* 

  * **Normal Map Decals**\
    Exceptionally important for adding extra details without adding massive triangle counts.
    [Youtube walkthrough](https://www.youtube.com/watch?v=66IGMnPgEW0)
* 

  * **Lightmap UVs**\
    Give every portion of the mesh unique surface area so that lighting calculations can save information to the right spots without issues.
    [Youtube Example](https://www.youtube.com/watch?v=UnUn4nRoh-E)
* 

  * **Ambient Occlusion Bake**\
    Help the lighting engine do a better job by making a texture to describe where the nooks, crannies, and edges of meshes are.
    [Tutorial Article](https://web.archive.org/web/20231202113004/https://www.katsbits.com/tutorials/blender/baking-ambient-occlusion.php)

## Help

Keep in mind these are common techniques and many more resources are available to learn from.

Feel free to ask for help in the `#general-help` channel on the [Discord server](https://discord.ficsit.app)
