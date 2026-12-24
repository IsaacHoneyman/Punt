using StbImageSharp;

static class SpriteGenerator
{
    static int Main(string[] args)
    {
        if (args.Length != 1) { Console.WriteLine("usage: ./sprite_generator <folder>"); return 1; } 
        (string[] header, string[] source) = TraverseFolder(args[0]);
        File.WriteAllLines("../../usersrc/libc/include/sprite.h", header);
        File.WriteAllLines("../../usersrc/libc/sprite.c", source);
        Console.WriteLine($"wrote {Directory.GetFiles(args[0]).Length} sprites to sprite.h & sprite.c");
        return 0;
    }

    static (string[], string[]) TraverseFolder(string path)
    {
        List<string> header = [], source = [];
        header.Add($$"""
        #pragma once
        #include <stdint.h>

        typedef struct {
            uint32_t width, height;
            uint32_t colour[15];
            const uint8_t* pixels;
        } Sprite;
        
        """);

        source.Add($$"""
        #include "sprite.h"
        
        """);

        foreach (var file in Directory.GetFiles(path))
        {
            var name = Path.GetFileNameWithoutExtension(file).ToUpper();
            header.Add($"extern const Sprite {name}_SPRITE;");
            source.Add($$"""const Sprite {{name}}_SPRITE = {""");
            var image = ImageResult.FromMemory(File.ReadAllBytes(file), ColorComponents.RedGreenBlueAlpha);
            EncodeImage(image, source);
        }

        return ([.. header], [.. source]);
    }

    static void EncodeImage(ImageResult image, List<string> source)
    {
        source.Add($"    .width = {image.Width},");
        source.Add($"    .height = {image.Height},");

        Dictionary<uint, uint> rarity = [];
        for (int i = 0; i < image.Data.Length; i += 4)
        {
            if (image.Data[i + 3] < 128) continue;
            uint colour = (uint)(image.Data[i] << 16 | image.Data[i + 1] << 8 | image.Data[i + 2]);
            rarity[colour] = rarity.GetValueOrDefault(colour) + 1;
        }

        var pallete = rarity.OrderByDescending(c => c.Value).Take(15).Select(c => c.Key).ToList();
        var colours = string.Join(", ", pallete.Select(c => $"0x{c:X6}"));
        source.Add($$"""    .colour = { {{colours}} },""");

        var pixels = new byte[(image.Width * image.Height + 1) / 2];
        for (int i = 0; i < image.Width * image.Height; i++)
        {
            int index = 15;
            if (image.Data[i * 4 + 3] >= 128)
            {
                int best = int.MaxValue;
                for (int j = 0; j < pallete.Count; j++)
                {
                    int r = image.Data[i * 4] - (int)(pallete[j] >> 16 & 0xFF);
                    int g = image.Data[i * 4 + 1] - (int)(pallete[j] >> 8 & 0xFF);
                    int b = image.Data[i * 4 + 2] - (int)(pallete[j] & 0xFF);
                    int distance = r * r + g * g + b * b;
                    if (distance >= best) continue;
                    best = distance;
                    index = j;
                }
            }
            pixels[i / 2] |= (byte)(index << (i % 2 * 4));
        }

        var bytes = string.Join(", ", pixels.Select(p => $"0x{p:X2}"));
        
        source.Add($$"""    .pixels = (const uint8_t[]){ {{bytes}} }""");
        source.Add("};\n");
    }
}