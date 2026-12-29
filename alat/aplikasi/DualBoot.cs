/* Bagian boot.img: menyisipkan menu "Android / Windows" ke dalam boot.img Android, untuk ROM dan kernel apa pun yang cocok dengan Redmi S2 (ysl).
   Menu, UEFI dan device tree-nya ikut di dalam .exe (isi.bin, dibuat bangun.py), jadi tidak butuh kompiler atau Python. Aturannya sama dengan ../buat_dualboot.py; uji_aplikasi.py membandingkan hasil keduanya.
   Ditulis untuk C# 5, yaitu kompiler yang sudah ada di setiap Windows (.NET Framework 4.8). */
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;

[assembly: AssemblyTitle("Windows Redmi S2")]
[assembly: AssemblyProduct("Windows Redmi S2")]
[assembly: AssemblyVersion("2.0.0.0")]
[assembly: AssemblyFileVersion("2.0.0.0")]

/* Kesalahan yang bisa dijelaskan ke pemakai; pesannya ditampilkan apa adanya. */
sealed class Salah : Exception { public Salah(string pesan) : base(pesan) { } }

static class B
{
    /* Dua bahasa: Indonesia kalau tampilan atau lokasi Windows-nya Indonesia, selain itu Inggris. Bisa diganti di jendela, atau lewat WINDOWSREDMIS2_LANG=id|en. */
    public static bool Indonesia = Tebak();
    static bool Tebak()
    {
        string p = Environment.GetEnvironmentVariable("WINDOWSREDMIS2_LANG"); if (!string.IsNullOrEmpty(p)) return p == "id"; string u = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName; if (u == "id" || u == "ms") return true;
        try { object n = Microsoft.Win32.Registry.GetValue(@"HKEY_CURRENT_USER\Control Panel\International\Geo", "Nation", null); return n != null && n.ToString() == "111"; } catch (Exception) { return false; }
    }
    public static string T(string id, string en) { return Indonesia ? id : en; }

    public static uint U32(byte[] b, long o) { return BitConverter.ToUInt32(b, checked((int)o)); }
    public static ulong U64(byte[] b, long o) { return BitConverter.ToUInt64(b, checked((int)o)); }
    public static uint BE(byte[] b, long o) { return (uint)(b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3]); }
    public static void Tulis(byte[] b, int o, uint v) { Buffer.BlockCopy(BitConverter.GetBytes(v), 0, b, o, 4); }
    public static int Rata(long n, int k) { return checked((int)((n + k - 1) / k * k)); }
    public static byte[] Potong(byte[] b, long o, long n) { byte[] r = new byte[n]; Buffer.BlockCopy(b, checked((int)o), r, 0, checked((int)n)); return r; }
    public static bool Sama(byte[] a, byte[] b) { if (a.Length != b.Length) return false; for (int i = 0; i < a.Length; i++) if (a[i] != b[i]) return false; return true; }
    public static string Teks(byte[] b, long o, int n) { return Encoding.ASCII.GetString(b, checked((int)o), n); }

    static readonly uint[] tabel = Enumerable.Range(0, 256).Select(i => { uint c = (uint)i; for (int j = 0; j < 8; j++) c = (c & 1) != 0 ? 0xEDB88320u ^ c >> 1 : c >> 1; return c; }).ToArray();
    public static uint Crc(byte[] b) { uint c = 0xFFFFFFFFu; foreach (byte x in b) c = tabel[(c ^ x) & 255] ^ c >> 8; return ~c; }
}

/* Yang ditempelkan: "YSLDB1\0\0", panjang menu, letak instruksi "kembali ke kernel" di dalam menu, panjang muatan, 0, sha256 dari menu + muatan, menu, muatan. */
static class Isi
{
    public static byte[] Menu, Muatan; public static int KeKernel;
    public static void Muat()
    {
        if (Menu != null) return;
        byte[] b; using (Stream s = Assembly.GetExecutingAssembly().GetManifestResourceStream("isi.bin")) using (MemoryStream m = new MemoryStream()) { s.CopyTo(m); b = m.ToArray(); }
        int n = (int)B.U32(b, 8), n2 = (int)B.U32(b, 16); byte[] h; using (SHA256 a = SHA256.Create()) h = a.ComputeHash(b, 56, b.Length - 56);
        if (B.Teks(b, 0, 6) != "YSLDB1" || b.Length != 56 + n + n2 || !B.Sama(h, B.Potong(b, 24, 32))) throw new Salah(B.T("Aplikasi ini rusak: isinya tidak utuh. Salin ulang berkas .exe-nya.", "This app is damaged: its contents are incomplete. Copy the .exe file again."));
        KeKernel = (int)B.U32(b, 12); Muatan = B.Potong(b, 56 + n, n2); Menu = B.Potong(b, 56, n);
    }
}

sealed class DeviceTree
{
    public int Panjang; public string Model = "?", Cocok = ""; uint[] msm = new uint[0], papan = new uint[0];
    public bool RedmiS2 { get { bool a = false, b = false; for (int i = 0; i + 1 < msm.Length; i += 2) a |= (msm[i] & 0xFFFF) == 0x125; for (int i = 0; i + 1 < papan.Length; i += 2) b |= papan[i] == 8 && papan[i + 1] == 0; return a && b; } }

    /* Hanya sifat di akar yang dibaca. null = bukan device tree yang utuh. */
    public static DeviceTree Baca(byte[] b, int o, int akhir)
    {
        if (o + 40 > akhir || B.BE(b, o) != 0xD00DFEED) return null;
        long n = B.BE(b, o + 4), st = B.BE(b, o + 8), ss = B.BE(b, o + 12); if (n < 56 || o + n > akhir || st + 8 > n || ss >= n) return null;
        DeviceTree d = new DeviceTree { Panjang = (int)n }; int kedalaman = 0; long p = o + st, batas = o + n;
        while (p + 4 <= batas)
        {
            uint t = B.BE(b, p); p += 4;
            if (t == 1) { if (++kedalaman > 1) return d; while (p < batas && b[p] != 0) p++; p = o + ((p + 1 - o + 3) & ~3L); }
            else if (t == 3)
            {
                if (p + 8 > batas) return null;
                long m = B.BE(b, p), q = o + ss + B.BE(b, p + 4); p += 8; if (p + m > batas || q >= batas) return null;
                long e = q; while (e < batas && b[e] != 0) e++; string nama = B.Teks(b, q, (int)(e - q));
                if (nama == "model") d.Model = B.Teks(b, p, (int)m).TrimEnd('\0'); else if (nama == "compatible") d.Cocok = B.Teks(b, p, (int)m).TrimEnd('\0').Replace('\0', ' ');
                else if (nama == "qcom,msm-id") d.msm = Angka(b, p, m); else if (nama == "qcom,board-id") d.papan = Angka(b, p, m);
                p = o + ((p + m - o + 3) & ~3L);
            }
            else if (t != 4) return d;
        }
        return null;
    }
    static uint[] Angka(byte[] b, long p, long n) { uint[] r = new uint[n / 4]; for (int i = 0; i < r.Length; i++) r[i] = B.BE(b, p + 4 * i); return r; }
}

/* boot.img yang sudah dibongkar. Kernel = Image asli; kalau berkasnya sudah berisi menu ini, menunya dilepas dulu. */
sealed class Citra
{
    const uint TANDA = 0x574C5359; const int BATAS_KERNEL = 0x3400000, PARTISI = 0x4000000;      /* bootloader menaruh device tree 0x3400000 sesudah awal RAM; partisi boot 64 MiB */
    public readonly byte[] Kepala, Kernel, Pohon, Ekor; public readonly int Hal, PanjangGzip; public readonly bool SudahAda; public readonly string Linux = "?"; public readonly DeviceTree Hp;
    readonly int letak, tujuan, nkernel; readonly uint versi; readonly byte[] pasangan;      /* pasangan = isi yang ikut dihitung di sha1 kepala sesudah kernel */

    public Citra(byte[] b)
    {
        if (b.Length < 2048 || B.Teks(b, 0, 8) != "ANDROID!") throw new Salah(B.T("Berkas ini bukan boot.img Android.", "This file is not an Android boot.img."));
        uint nk = B.U32(b, 8), nr = B.U32(b, 16), ns = B.U32(b, 24), hal = B.U32(b, 36); versi = B.U32(b, 40);
        if (versi == 3 || versi == 4) throw new Salah(string.Format(B.T("boot.img ini bergaya baru (versi {0}), untuk HP yang lebih baru. Redmi S2 memakai versi 0.", "This boot.img uses a newer format (version {0}) meant for newer phones. The Redmi S2 uses version 0."), versi));
        if (hal != 2048 && hal != 4096 && hal != 8192 && hal != 16384) throw new Salah(string.Format(B.T("Kepala boot.img ini rusak (ukuran halaman {0}).", "The header of this boot.img is damaged (page size {0})."), hal));
        Hal = (int)hal; nkernel = checked((int)Math.Min(nk, int.MaxValue));
        /* bagian sesudah kernel: ramdisk, second, lalu "dt" gaya Qualcomm, atau dtbo recovery (versi 1) dan dtb (versi 2) */
        List<uint> n = new List<uint> { nr, ns }; if (versi > 4) n.Add(versi); else if (versi > 0) { n.Add(B.U32(b, 1632)); if (versi == 2) n.Add(B.U32(b, 1648)); }
        long p = Hal, awalEkor = Hal + ((long)nk + Hal - 1) / Hal * Hal; if (nk == 0 || p + nk > b.Length) throw new Salah(B.T("boot.img ini terpotong: kernelnya tidak lengkap.", "This boot.img is cut off: its kernel is incomplete."));
        long q = awalEkor; MemoryStream s = new MemoryStream();
        foreach (uint u in n) { if (q + u > b.Length && u > 0) throw new Salah(B.T("boot.img ini terpotong: isinya kurang dari yang tertulis di kepalanya.", "This boot.img is cut off: it holds less than its header says.")); s.Write(b, (int)Math.Min(q, b.Length), (int)u); s.Write(BitConverter.GetBytes(u), 0, 4); q += ((long)u + Hal - 1) / Hal * Hal; }
        pasangan = versi > 0 && n[2] == 0 && versi > 4 ? B.Potong(s.ToArray(), 0, s.Length - 4) : s.ToArray(); Kepala = B.Potong(b, 0, Hal); Ekor = new byte[q - awalEkor]; Buffer.BlockCopy(b, (int)Math.Min(awalEkor, b.Length), Ekor, 0, (int)Math.Max(0, Math.Min(Ekor.Length, b.Length - awalEkor)));

        int akhir = Hal + nkernel; if (nkernel < 1024 || b[Hal] != 0x1F || b[Hal + 1] != 0x8B || b[Hal + 2] != 8) throw new Salah(B.T("Isinya bukan kernel Android yang dimampatkan gzip. Pakai boot.img dari ROM-nya, bukan lk2nd atau UEFI.", "This does not contain a gzip-compressed Android kernel. Use the boot.img of the ROM, not lk2nd or UEFI."));
        byte[] k = Urai(b, SesudahKepala(b, Hal, akhir), akhir); uint crc = B.Crc(k); int e = -1;
        for (int i = Hal + 18; i + 8 <= akhir && e < 0; i++) if (B.U32(b, i) == crc && B.U32(b, i + 4) == (uint)k.Length && (i + 8 == akhir || i + 12 <= akhir && B.BE(b, i + 8) == 0xD00DFEED)) e = i + 8;
        if (e < 0) throw new Salah(B.T("Kernel di dalam boot.img ini rusak (jumlah periksanya tidak cocok).", "The kernel in this boot.img is damaged (its checksum does not match)."));
        PanjangGzip = e - Hal; Pohon = B.Potong(b, e, akhir - e);
        if (k.Length < 0x1000 || B.Teks(k, 56, 3) != "ARM" || k[59] != 0x64) throw new Salah(B.T("Kernel di dalam boot.img ini bukan kernel 64-bit (arm64).", "The kernel in this boot.img is not a 64-bit (arm64) kernel."));
        if (B.U64(k, 0x48) == 0x9C000000) throw new Salah(B.T("Ini image UEFI untuk Windows, bukan boot.img Android. Pakai boot.img dari ROM-nya.", "This is the UEFI image for Windows, not an Android boot.img. Use the boot.img of the ROM."));

        for (letak = 0; ; letak += 4) { if (letak > 4) throw new Salah(B.T("Awal kernel ini tidak dikenal, jadi menu tidak bisa disisipkan.", "The start of this kernel is not recognised, so the menu cannot be added.")); uint i = B.U32(k, letak); if (i >> 25 == 10) { tujuan = letak + (int)((i & 0x1FFFFFF) << 2); break; } }
        if (tujuan < 64 || tujuan >= k.Length) throw new Salah(B.T("Awal kernel ini tidak dikenal, jadi menu tidak bisa disisipkan.", "The start of this kernel is not recognised, so the menu cannot be added."));
        if ((tujuan & 4095) == 0) for (int i = tujuan + 4096; i + 64 <= k.Length && i <= tujuan + 0x100000; i += 4096)
            if (B.U32(k, i) == TANDA)
            {
                uint asli = B.U32(k, i + 12); if (asli == 0 || asli > tujuan || tujuan - asli >= 4096) throw new Salah(B.T("boot.img ini sudah berisi menu dual boot dari versi percobaan. Pakai boot.img asli dari ROM-nya.", "This boot.img already holds a test version of the dual boot menu. Use the original boot.img of the ROM."));
                SudahAda = true; byte[] a = B.Potong(k, 0, asli); Buffer.BlockCopy(k, i + 24, a, 0, 8); k = a; uint j = B.U32(k, letak);
                if (j >> 25 != 10) throw new Salah(B.T("Menu lama di boot.img ini rusak. Pakai boot.img asli dari ROM-nya.", "The old menu in this boot.img is damaged. Use the original boot.img of the ROM.")); tujuan = letak + (int)((j & 0x1FFFFFF) << 2); break;
            }
        Kernel = k; byte[] cari = Encoding.ASCII.GetBytes("Linux version "); int v = Cari(k, cari);
        if (v >= 0) { int w = v + cari.Length, x = w; while (x < k.Length && x < w + 90 && k[x] > 32 && k[x] < 127) x++; Linux = B.Teks(k, w, x - w); }

        List<DeviceTree> d = new List<DeviceTree>(); Kumpulkan(d, Pohon); if (d.Count == 0) Kumpulkan(d, Ekor);
        Hp = d.FirstOrDefault(x => x.RedmiS2 && x.Cocok.Contains("xiaomi,ysl")) ?? d.FirstOrDefault(x => x.RedmiS2);
        if (d.Count == 0) throw new Salah(B.T("Di boot.img ini tidak ada device tree, jadi tidak bisa dipastikan untuk Redmi S2.", "This boot.img has no device tree, so it cannot be confirmed to be for the Redmi S2."));
        if (Hp == null) throw new Salah(B.T("boot.img ini bukan untuk Redmi S2 (ysl). Isinya untuk: ", "This boot.img is not for the Redmi S2 (ysl). It is for: ") + string.Join("; ", d.Select(x => x.Model).Distinct().Take(3)) + ".");
    }

    static int SesudahKepala(byte[] b, int o, int akhir)      /* kepala gzip */
    {
        int f = b[o + 3], p = o + 10; if ((f & 4) != 0) p += 2 + (b[p] | b[p + 1] << 8);
        for (int i = 8; i <= 16; i += 8) if ((f & i) != 0) { while (p < akhir && b[p] != 0) p++; p++; }
        if ((f & 2) != 0) p += 2; if (p >= akhir) throw new Salah(B.T("Kernel di dalam boot.img ini rusak.", "The kernel in this boot.img is damaged.")); return p;
    }
    static byte[] Urai(byte[] b, int o, int akhir)
    {
        MemoryStream h = new MemoryStream(48 << 20); byte[] t = new byte[1 << 16]; int n;
        try { using (DeflateStream d = new DeflateStream(new MemoryStream(b, o, akhir - o, false), CompressionMode.Decompress)) while ((n = d.Read(t, 0, t.Length)) > 0) { h.Write(t, 0, n); if (h.Length > 128 << 20) throw new Salah(B.T("Kernel di dalam boot.img ini terlalu besar.", "The kernel in this boot.img is too large.")); } }
        catch (InvalidDataException) { throw new Salah(B.T("Kernel di dalam boot.img ini rusak.", "The kernel in this boot.img is damaged.")); }
        return h.ToArray();
    }
    static int Cari(byte[] b, byte[] c) { for (int i = Array.IndexOf(b, c[0]); i >= 0 && i + c.Length <= b.Length; i = Array.IndexOf(b, c[0], i + 1)) { int j = 1; while (j < c.Length && b[i + j] == c[j]) j++; if (j == c.Length) return i; } return -1; }
    static void Kumpulkan(List<DeviceTree> d, byte[] b)
    {
        for (int i = 0; i + 40 <= b.Length;) { DeviceTree t = b[i] == 0xD0 ? DeviceTree.Baca(b, i, b.Length) : null; if (t != null) { d.Add(t); i += t.Panjang; } else i++; }
    }

    /* Kernel + menu + muatan. Menu ditaruh rata 4 KiB sesudah akhir kernel; yang berubah di kernel hanya lompatan pertamanya. */
    byte[] KernelBaru()
    {
        int awal = B.Rata(Kernel.Length, 4096), m = awal + Isi.Menu.Length; byte[] r = new byte[m + Isi.Muatan.Length];
        Buffer.BlockCopy(Kernel, 0, r, 0, Kernel.Length); Buffer.BlockCopy(Isi.Menu, 0, r, awal, Isi.Menu.Length); Buffer.BlockCopy(Isi.Muatan, 0, r, m, Isi.Muatan.Length);
        B.Tulis(r, m + 12, (uint)Kernel.Length); Buffer.BlockCopy(Kernel, 0, r, m + 24, 8);
        B.Tulis(r, letak, 5u << 26 | (uint)(awal - letak) >> 2); int l = awal + Isi.KeKernel; B.Tulis(r, l, 5u << 26 | (uint)(tujuan - l) >> 2 & 0x3FFFFFF); return r;
    }

    /* gzip dengan kepala 10 byte seperti boot.img ROM. Device tree di belakangnya dijaga di letak (mod 8) yang sama, dengan 0..7 blok kosong di awal. */
    static byte[] Mampat(byte[] u, int sisa)
    {
        MemoryStream h = new MemoryStream(24 << 20); byte[] isi; using (MemoryStream m = new MemoryStream(24 << 20)) { using (DeflateStream d = new DeflateStream(m, CompressionLevel.Optimal, true)) d.Write(u, 0, u.Length); isi = m.ToArray(); }
        h.Write(new byte[] { 0x1F, 0x8B, 8, 0, 0, 0, 0, 0, 2, 3 }, 0, 10); while ((h.Length + isi.Length + 8) % 8 != sisa) h.Write(new byte[] { 0, 0, 0, 0xFF, 0xFF }, 0, 5);
        h.Write(isi, 0, isi.Length); h.Write(BitConverter.GetBytes(B.Crc(u)), 0, 4); h.Write(BitConverter.GetBytes((uint)u.Length), 0, 4); return h.ToArray();
    }

    public byte[] DenganMenu()
    {
        Isi.Muat(); byte[] u = KernelBaru(); long ujung = Math.Max(0x80000, (long)B.U64(Kernel, 8)) + u.Length;
        if (ujung > BATAS_KERNEL) throw new Salah(string.Format(B.T("Kernel ini terlalu besar: bersama menu dan UEFI butuh {0:N1} MiB, batas bootloader Redmi S2 {1:N0} MiB.", "This kernel is too large: with the menu and UEFI it needs {0:N1} MiB, and the Redmi S2 bootloader allows {1:N0} MiB."), ujung / 1048576.0, BATAS_KERNEL / 1048576.0));
        byte[] g = Mampat(u, PanjangGzip % 8), k = new byte[g.Length + Pohon.Length]; Buffer.BlockCopy(g, 0, k, 0, g.Length); Buffer.BlockCopy(Pohon, 0, k, g.Length, Pohon.Length);
        int geser = B.Rata(k.Length, Hal) - B.Rata(nkernel, Hal); byte[] kep = (byte[])Kepala.Clone(); B.Tulis(kep, 8, (uint)k.Length);
        if (versi == 1 || versi == 2) { ulong o = B.U64(kep, 1636); if (o != 0) Buffer.BlockCopy(BitConverter.GetBytes(o + (ulong)(long)geser), 0, kep, 1636, 8); }
        using (SHA1 a = SHA1.Create()) { a.TransformBlock(k, 0, k.Length, null, 0); a.TransformBlock(BitConverter.GetBytes((uint)k.Length), 0, 4, null, 0); a.TransformFinalBlock(pasangan, 0, pasangan.Length); Array.Clear(kep, 576, 32); Buffer.BlockCopy(a.Hash, 0, kep, 576, 20); }
        byte[] r = new byte[Hal + B.Rata(k.Length, Hal) + Ekor.Length]; if (r.Length > PARTISI) throw new Salah(string.Format(B.T("Hasilnya {0:N1} MiB, lebih besar dari partisi boot Redmi S2 (64 MiB).", "The result is {0:N1} MiB, larger than the boot partition of the Redmi S2 (64 MiB)."), r.Length / 1048576.0));
        Buffer.BlockCopy(kep, 0, r, 0, Hal); Buffer.BlockCopy(k, 0, r, Hal, k.Length); Buffer.BlockCopy(Ekor, 0, r, Hal + B.Rata(k.Length, Hal), Ekor.Length); return r;
    }

    /* Berkas yang sudah ditulis dibaca ulang dari disk: harus terbongkar lagi menjadi kernel, device tree dan ramdisk yang sama persis. */
    public void Cocokkan(byte[] hasil)
    {
        Citra c = new Citra(hasil); byte[] a = (byte[])Kepala.Clone(), b = (byte[])c.Kepala.Clone(); foreach (byte[] x in new[] { a, b }) { Array.Clear(x, 8, 4); Array.Clear(x, 576, 32); if (versi == 1 || versi == 2) Array.Clear(x, 1636, 8); }
        if (!c.SudahAda || !B.Sama(c.Kernel, Kernel) || !B.Sama(c.Pohon, Pohon) || !B.Sama(c.Ekor, Ekor) || !B.Sama(a, b) || !B.Sama(c.KernelBaru(), KernelBaru())) throw new Salah(B.T("Hasilnya tidak cocok saat dibaca ulang, jadi dibuang. Coba lagi, atau simpan di disk lain.", "The result did not match when read back, so it was discarded. Try again, or save to another disk."));
    }
}

static class Kerja
{
    /* Isi boot.img, dari berkas .img langsung atau dari dalam zip ROM. */
    public static byte[] Baca(string jalur, out string nama)
    {
        nama = Path.GetFileName(jalur); byte[] awal = new byte[4]; int n; using (FileStream f = new FileStream(jalur, FileMode.Open, FileAccess.Read, FileShare.ReadWrite)) { n = f.Read(awal, 0, 4); if (f.Length > 256L << 20 && !(awal[0] == 'P' && awal[1] == 'K')) throw new Salah(B.T("Berkas ini terlalu besar untuk boot.img.", "This file is too large to be a boot.img.")); }
        if (n < 4 || awal[0] != 'P' || awal[1] != 'K' || awal[2] != 3) return File.ReadAllBytes(jalur);
        try
        {
            using (ZipArchive z = ZipFile.OpenRead(jalur))
            {
                ZipArchiveEntry e = z.Entries.Where(x => x.Name.Equals("boot.img", StringComparison.OrdinalIgnoreCase)).OrderBy(x => x.FullName.Length).FirstOrDefault();
                if (e == null && z.Entries.Any(x => x.Name == "anykernel.sh")) throw new Salah(B.T("Ini zip kernel (AnyKernel), bukan ROM. Pasang dulu lewat TWRP, lalu ambil boot.img-nya dari HP dengan: adb pull /dev/block/bootdevice/by-name/boot boot.img", "This is a kernel zip (AnyKernel), not a ROM. Install it with TWRP first, then fetch the boot.img from the phone with: adb pull /dev/block/bootdevice/by-name/boot boot.img"));
                if (e == null) throw new Salah(B.T("Di dalam zip ini tidak ada boot.img.", "There is no boot.img in this zip.")); if (e.Length > 256L << 20) throw new Salah(B.T("boot.img di dalam zip ini terlalu besar.", "The boot.img in this zip is too large."));
                nama += " > " + e.FullName; using (Stream s = e.Open()) using (MemoryStream m = new MemoryStream((int)e.Length)) { s.CopyTo(m); return m.ToArray(); }
            }
        }
        catch (InvalidDataException) { throw new Salah(B.T("Berkas zip ini rusak atau belum selesai diunduh.", "This zip file is damaged or its download is incomplete.")); }
    }
    public static string NamaHasil(string jalur) { string n = Path.GetFileNameWithoutExtension(jalur); if (n.EndsWith("-dualboot", StringComparison.OrdinalIgnoreCase)) n = n.Substring(0, n.Length - 9); return n + (Path.GetExtension(jalur).Equals(".zip", StringComparison.OrdinalIgnoreCase) ? "-boot" : "") + "-dualboot.img"; }

    /* Ditulis ke berkas sementara dulu, dibaca ulang, baru diberi nama akhir. Berkas asal tidak pernah ditimpa. */
    public static void Buat(Citra c, string asal, string tujuan)
    {
        if (string.Equals(Path.GetFullPath(asal), Path.GetFullPath(tujuan), StringComparison.OrdinalIgnoreCase)) throw new Salah(B.T("Hasilnya tidak boleh menimpa berkas asal. Pilih nama lain.", "The result must not overwrite the original file. Choose another name."));
        byte[] b = c.DenganMenu(); string s = tujuan + ".sementara";
        try { using (FileStream f = new FileStream(s, FileMode.Create, FileAccess.Write)) { f.Write(b, 0, b.Length); f.Flush(true); } byte[] r = File.ReadAllBytes(s); if (!B.Sama(r, b)) throw new Salah(B.T("Berkas hasil berubah saat ditulis. Periksa disknya.", "The result changed while being written. Check the disk.")); c.Cocokkan(r); if (File.Exists(tujuan)) File.Delete(tujuan); File.Move(s, tujuan); }
        finally { if (File.Exists(s)) File.Delete(s); }
    }
    public static string Pesan(Exception e)
    {
        while (e is AggregateException || e is TargetInvocationException) e = e.InnerException;
        if (e is Salah) return e.Message; if (e is UnauthorizedAccessException) return B.T("Windows tidak mengizinkan berkas itu dibuka atau ditulis. Pilih folder lain, misalnya Dokumen.", "Windows does not allow that file to be opened or written. Choose another folder, such as Documents."); if (e is IOException) return B.T("Berkasnya tidak bisa dibaca atau ditulis: ", "The file cannot be read or written: ") + e.Message;
        if (e is OutOfMemoryException) return B.T("Memori PC tidak cukup. Tutup program lain lalu coba lagi.", "The PC is out of memory. Close other programs and try again."); return B.T("Terjadi galat yang tidak terduga: ", "An unexpected error occurred: ") + e.GetType().Name + ", " + e.Message;
    }
}
