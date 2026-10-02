// Builds the multi-resolution SAS Outline launcher icon without external tools.
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Text;

internal static class IconBuilder
{
    static Bitmap Render(int size)
    {
        var bitmap = new Bitmap(size, size, PixelFormat.Format32bppArgb);
        using (Graphics g = Graphics.FromImage(bitmap))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.Clear(Color.Transparent);
            float scale = size / 256f;
            g.ScaleTransform(scale, scale);
            using (var tile = new SolidBrush(Color.FromArgb(18, 28, 48)))
            using (var tilePath = Rounded(12, 12, 232, 232, 42)) g.FillPath(tile, tilePath);
            using (var paper = new SolidBrush(Color.FromArgb(246, 250, 255)))
            using (var page = Rounded(47, 28, 162, 200, 18)) g.FillPath(paper, page);
            using (var cyan = new SolidBrush(Color.FromArgb(39, 208, 203)))
                g.FillRectangle(cyan, 68, 53, 120, 12);
            using (var green = new SolidBrush(Color.FromArgb(173, 238, 94)))
                g.FillRectangle(green, 68, 82, 18, 12);
            using (var blue = new SolidBrush(Color.FromArgb(65, 138, 255)))
                g.FillRectangle(blue, 94, 82, 84, 12);
            using (var green = new SolidBrush(Color.FromArgb(173, 238, 94)))
                g.FillRectangle(green, 68, 108, 18, 12);
            using (var teal = new SolidBrush(Color.FromArgb(39, 170, 173)))
                g.FillRectangle(teal, 94, 108, 67, 12);
            using (var blue = new SolidBrush(Color.FromArgb(65, 138, 255)))
                g.FillRectangle(blue, 68, 134, 106, 12);
            using (var teal = new SolidBrush(Color.FromArgb(39, 170, 173)))
                g.FillRectangle(teal, 68, 160, 77, 12);
            using (var lime = new SolidBrush(Color.FromArgb(173, 238, 94)))
            using (var outline = new Pen(Color.FromArgb(18, 28, 48), 7))
            using (var badge = Rounded(126, 157, 102, 64, 18))
            {
                g.FillPath(lime, badge);
                g.DrawPath(outline, badge);
            }
            using (var font = new Font("Segoe UI", 25, FontStyle.Bold, GraphicsUnit.Pixel))
            using (var ink = new SolidBrush(Color.FromArgb(18, 28, 48)))
            using (var format = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center })
                g.DrawString("SAS", font, ink, new RectangleF(128, 159, 98, 60), format);
        }
        return bitmap;
    }

    static GraphicsPath Rounded(float x, float y, float width, float height, float radius)
    {
        float d = radius * 2;
        var p = new GraphicsPath();
        p.AddArc(x, y, d, d, 180, 90);
        p.AddArc(x + width - d, y, d, d, 270, 90);
        p.AddArc(x + width - d, y + height - d, d, d, 0, 90);
        p.AddArc(x, y + height - d, d, d, 90, 90);
        p.CloseFigure();
        return p;
    }

    static void Main(string[] args)
    {
        if (args.Length != 1) throw new ArgumentException("Pass the output .ico path.");
        int[] sizes = { 16, 24, 32, 48, 64, 128, 256 };
        byte[][] frames = new byte[sizes.Length][];
        for (int i = 0; i < sizes.Length; i++)
        using (Bitmap image = Render(sizes[i]))
        using (var stream = new MemoryStream())
        {
            image.Save(stream, ImageFormat.Png);
            frames[i] = stream.ToArray();
        }
        using (var output = new BinaryWriter(File.Create(args[0])))
        {
            output.Write((ushort)0); output.Write((ushort)1); output.Write((ushort)frames.Length);
            int offset = 6 + frames.Length * 16;
            for (int i = 0; i < sizes.Length; i++)
            {
                output.Write((byte)(sizes[i] == 256 ? 0 : sizes[i]));
                output.Write((byte)(sizes[i] == 256 ? 0 : sizes[i]));
                output.Write((byte)0); output.Write((byte)0);
                output.Write((ushort)1); output.Write((ushort)32);
                output.Write((uint)frames[i].Length); output.Write((uint)offset);
                offset += frames[i].Length;
            }
            foreach (byte[] frame in frames) output.Write(frame);
        }
    }
}
