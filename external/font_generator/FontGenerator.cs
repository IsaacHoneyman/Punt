using StbImageSharp;

static class FontGenerator
{
    static int Main(string[] args)
    {
        if (args.Length != 1) { Console.WriteLine("usage: ./font_generator <folder>"); return 1; } 
        (string[] header, string[] source) = TraverseFolder(args[0]);
        File.WriteAllLines("../../usersrc/libc/include/font.h", header);
        File.WriteAllLines("../../usersrc/libc/font.c", source);
        Console.WriteLine($"wrote {Directory.GetFiles(args[0]).Length} fonts to font.h & font.c");
        return 0;
    }

    static (string[], string[]) TraverseFolder(string path)
    {
        List<string> header = [], source = [];
        header.Add($$"""
        #pragma once
        #include <stdint.h>

        typedef struct {
            uint8_t width;
            uint8_t rows[16];
        } Glyph;

        int64_t text_width(const Glyph* font, const char* text, uint8_t scale);

        """);

        source.Add($$"""
        #include "font.h"

        int64_t text_width(const Glyph* font, const char* text, uint8_t scale) {
            int64_t width = 0;
            for (; *text; ++text) width += font[*text - ' '].width * scale;
            return width;
        }

        """);

        foreach (var file in Directory.GetFiles(path))
        {
            var name = Path.GetFileNameWithoutExtension(file).ToUpper();
            header.Add($"extern const Glyph {name}_FONT[95];");
            source.Add($$"""const Glyph {{name}}_FONT[95] = {""");
            var image = ImageResult.FromMemory(File.ReadAllBytes(file), ColorComponents.RedGreenBlueAlpha);
            EncodeImage(image, source, name.Contains("MONO"));
        }

        return ([.. header], [.. source]);
    }

    static void EncodeImage(ImageResult image, List<string> source, bool isMono)
    {
        for (uint c = ' '; c <= '~'; ++c)
        {
            uint n = c - ' ';
            uint x = n % 16 * 8, y = (n / 16) * 16; 

            var rows = new byte[16];
            int width = c == ' ' ? 4 : 0;
            for (int col = 0; col < 8; ++col)
                for (int r = 0; r < 16; ++r)
                    if (image.Data[((y + r) * image.Width + (x + col)) * 4 + 3] >= 128) {
                        rows[r] |= (byte)(0x80 >> col);
                        width = Math.Max(width, col + 2);
                    }

            var bytes = string.Join(", ", rows.Select(b => $"0x{b:X2}"));
            source.Add($$"""    { {{(isMono ? 8 : width)}}, { {{bytes}} } },""");
        }

        source.Add("};\n");
    }
}