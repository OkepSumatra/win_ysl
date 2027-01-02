/* Pembuat kartu SD Windows untuk Redmi S2, seluruhnya di PC lewat pembaca kartu: unduh Windows dari Microsoft, pasang ke disk virtual, setel, pasang semua driver, lalu tulis ke kartu dan baca ulang.
   Hanya memakai alat bawaan Windows (dism, diskpart, bcdboot, bcdedit, PowerShell). Butuh hak administrator. Kartu dipilih pemakai; disk sistem dan harddisk tidak pernah ditawarkan. */
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Management;
using System.Net;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using Microsoft.Win32;
using Microsoft.Win32.SafeHandles;

sealed class Dibatalkan : Exception { }

/* Disk mentah: \\.\PhysicalDriveN. Letak dan panjang kelipatan 512. */
sealed class Cakram : IDisposable
{
    [DllImport("kernel32", SetLastError = true, CharSet = CharSet.Unicode)] static extern SafeFileHandle CreateFileW(string n, uint a, uint s, IntPtr k, uint b, uint f, IntPtr t);
    [DllImport("kernel32", SetLastError = true)] static extern bool ReadFile(SafeFileHandle h, byte[] b, int n, out int j, IntPtr o);
    [DllImport("kernel32", SetLastError = true)] static extern bool WriteFile(SafeFileHandle h, IntPtr b, int n, out int j, IntPtr o);
    [DllImport("kernel32", SetLastError = true)] static extern bool SetFilePointerEx(SafeFileHandle h, long l, IntPtr k, uint c);
    [DllImport("kernel32", SetLastError = true)] static extern bool DeviceIoControl(SafeFileHandle h, uint k, byte[] m, int nm, byte[] o, int no, out int j, IntPtr l);
    readonly SafeFileHandle h; public readonly long Ukuran; public readonly string Nama;
    public Cakram(string nama, bool tulis) { Nama = nama; h = CreateFileW(nama, tulis ? 0xC0000000u : 0x80000000u, 3, IntPtr.Zero, 3, 0, IntPtr.Zero); if (h.IsInvalid) throw new IOException(nama + ": " + new Win32Exception().Message); byte[] b = new byte[8]; if (nama.Contains("PhysicalDrive")) { Kendali(h, 0x7405C, null, b, true); Ukuran = BitConverter.ToInt64(b, 0); } else if (!nama.StartsWith(@"\\.\")) Ukuran = new FileInfo(nama).Length; }
    public void Dispose() { h.Dispose(); }
    public static bool Kendali(SafeFileHandle h, uint kode, byte[] masuk, byte[] keluar, bool harus) { int j; bool r = DeviceIoControl(h, kode, masuk, masuk == null ? 0 : masuk.Length, keluar, keluar == null ? 0 : keluar.Length, out j, IntPtr.Zero); if (!r && harus) throw new IOException("IOCTL " + kode.ToString("X") + ": " + new Win32Exception().Message); return r; }
    public bool Kendali(uint kode, byte[] masuk, byte[] keluar) { return Kendali(h, kode, masuk, keluar, false); }
    public byte[] Baca(long letak, int n) { byte[] b = new byte[n]; Baca(letak, b, n); return b; }
    public void Baca(long letak, byte[] b, int n) { int j; if (!SetFilePointerEx(h, letak, IntPtr.Zero, 0) || !ReadFile(h, b, n, out j, IntPtr.Zero)) throw new IOException(B.T("Gagal membaca disk: ", "Cannot read the disk: ") + new Win32Exception().Message); if (j != n) throw new IOException(B.T("Pembacaan disk berhenti di tengah.", "Reading the disk stopped halfway.")); }
    public void Tulis(long letak, byte[] b, int o, int n) { GCHandle g = GCHandle.Alloc(b, GCHandleType.Pinned); try { int j; if (!SetFilePointerEx(h, letak, IntPtr.Zero, 0) || !WriteFile(h, g.AddrOfPinnedObject() + o, n, out j, IntPtr.Zero)) throw new IOException(B.T("Gagal menulis ke kartu: ", "Cannot write to the card: ") + new Win32Exception().Message); if (j != n) throw new IOException(B.T("Penulisan ke kartu berhenti di tengah.", "Writing to the card stopped halfway.")); } finally { g.Free(); } }

    /* nomor disk tempat volume itu berada; -1 = tidak diketahui. Tidak butuh hak admin. */
    public static int NomorDisk(string volume) { using (SafeFileHandle v = CreateFileW(volume, 0, 3, IntPtr.Zero, 3, 0, IntPtr.Zero)) { byte[] b = new byte[12]; return !v.IsInvalid && Kendali(v, 0x2D1080, null, b, false) && BitConverter.ToInt32(b, 0) == 7 ? BitConverter.ToInt32(b, 4) : -1; } }
}

sealed class KartuSd
{
    public int Nomor; public string Nama; public long Ukuran; public bool Maya, Terkunci; public readonly List<string> Huruf = new List<string>(); public string Isi = "";
    public override string ToString() { return string.Format("{0}, {1:N1} GB{2}", Nama, Ukuran / 1e9, Isi.Length > 0 ? " (" + Isi + ")" : ""); }

    /* Hanya media lepasan lewat USB atau pembaca SD, bukan disk boot atau sistem. Harddisk USB tidak ditampilkan. "maya" hanya untuk uji: disk virtual. */
    public static List<KartuSd> Cari(bool maya)
    {
        List<KartuSd> r = new List<KartuSd>(); Dictionary<int, string> media = new Dictionary<int, string>();
        using (ManagementObjectSearcher s = new ManagementObjectSearcher("SELECT Index, MediaType FROM Win32_DiskDrive")) foreach (ManagementBaseObject o in s.Get()) media[Convert.ToInt32(o["Index"])] = (o["MediaType"] as string) ?? "";
        using (ManagementObjectSearcher s = new ManagementObjectSearcher(@"root\Microsoft\Windows\Storage", "SELECT Number, FriendlyName, Size, BusType, IsBoot, IsSystem, IsReadOnly FROM MSFT_Disk"))
            foreach (ManagementBaseObject o in s.Get())
            {
                int n = Convert.ToInt32(o["Number"]), bus = Convert.ToInt32(o["BusType"]); string m; if (Convert.ToBoolean(o["IsBoot"]) || Convert.ToBoolean(o["IsSystem"]) || Convert.ToInt64(o["Size"]) <= 0) continue;
                bool v = bus == 15; if (v ? !maya : !((bus == 7 || bus == 12 || bus == 13) && media.TryGetValue(n, out m) && m.StartsWith("Removable", StringComparison.OrdinalIgnoreCase))) continue;
                r.Add(new KartuSd { Nomor = n, Nama = ((o["FriendlyName"] as string) ?? "?").Trim(), Ukuran = Convert.ToInt64(o["Size"]), Maya = v, Terkunci = Convert.ToBoolean(o["IsReadOnly"]) });
            }
        foreach (DriveInfo d in DriveInfo.GetDrives())
        {
            if (d.DriveType != DriveType.Removable && !(maya && d.DriveType == DriveType.Fixed)) continue; KartuSd k = r.FirstOrDefault(x => x.Nomor == Cakram.NomorDisk(@"\\.\" + d.Name.Substring(0, 2))); if (k == null) continue;
            string nama = ""; try { if (d.IsReady) nama = d.VolumeLabel; } catch (IOException) { } catch (UnauthorizedAccessException) { } k.Huruf.Add(d.Name.Substring(0, 2)); k.Isi += (k.Isi.Length > 0 ? ", " : "") + d.Name.Substring(0, 2) + (nama.Length > 0 ? " " + nama : "");
        }
        return r.OrderBy(x => x.Nomor).ToList();
    }
}

sealed class PembuatKartu
{
    public const long ESD_N = 3918917243; const string ESD_SHA = "9af42a9852fdb990f92b9a441539659e9a0d528d73479e9666573fc848002a84", ESD_NAMA = "22000.318.211104-1236.co_release_svc_refresh_CLIENTCONSUMER_RET_A64FRE_en-us.esd";
    const string ESD_URL = "http://dl.delivery.mp.microsoft.com/filestreamingservice/files/78630d4b-9cdc-44ee-9c4a-fd14e8d72936/" + ESD_NAMA; public const long KARTU_MIN = 29000000000, RUANG = 16L << 30; const int BUTIR = 64 << 10, POTONG = 4 << 20, MIB = 1 << 20;
    public Action<string, double> Lapor = delegate { }; public volatile bool Batalkan; public readonly string Folder, Catatan; readonly object kunci = new object(); Process anak; string langkah = "";
    static string T(string id, string en) { return B.T(id, en); }

    public PembuatKartu(string folder) { Folder = folder; Directory.CreateDirectory(folder); Catatan = Path.Combine(folder, "catatan.txt"); File.WriteAllText(Catatan, DateTime.Now + " " + Environment.OSVersion + "\r\n"); }
    public static bool Admin { get { using (WindowsIdentity w = WindowsIdentity.GetCurrent()) return new WindowsPrincipal(w).IsInRole(WindowsBuiltInRole.Administrator); } }
    public static string EsdDi(string folder) { return Path.Combine(folder, ESD_NAMA); }
    public static bool NamaSah(string n) { return Regex.IsMatch(n, @"^[A-Za-z0-9][A-Za-z0-9 _-]{0,18}[A-Za-z0-9]$|^[A-Za-z0-9]$") && !new[] { "administrator", "guest", "defaultaccount", "wdagutilityaccount", "redmi-s2", "system", "con", "prn", "aux", "nul", "none" }.Contains(n.ToLowerInvariant()); }

    void Catat(string t) { lock (kunci) File.AppendAllText(Catatan, DateTime.Now.ToString("HH:mm:ss ") + t.TrimEnd() + "\r\n"); }
    void Mulai(string t) { Periksa(); langkah = t; Catat("== " + t); Lapor(t, -1); }
    void Maju(double f) { Lapor(langkah, f); }
    void Periksa() { if (Batalkan) throw new Dibatalkan(); }
    public void HentikanAnak() { Batalkan = true; Process p = anak; try { if (p != null && !p.HasExited) p.Kill(); } catch (InvalidOperationException) { } catch (Win32Exception) { } }

    /* ---- menjalankan alat bawaan Windows; kemajuan "12.3%" dari dism diteruskan ---- */
    string Jalankan(string alat, string arg, bool bebas = false, string masukan = null)
    {
        Periksa(); Catat("> " + alat + " " + (arg.Length > 600 ? arg.Substring(0, 600) + "..." : arg)); StringBuilder k = new StringBuilder(), baris = new StringBuilder(); string sys = Environment.GetFolderPath(Environment.SpecialFolder.System);
        using (Process p = new Process())
        {
            p.StartInfo = new ProcessStartInfo(alat == "powershell.exe" ? Path.Combine(sys, @"WindowsPowerShell\v1.0\powershell.exe") : Path.Combine(sys, alat), arg) { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true, RedirectStandardInput = true };
            if (alat == "powershell.exe") p.StartInfo.EnvironmentVariables.Remove("PSModulePath");      /* warisan dari PowerShell 7 membuat drive Cert: tidak ada */
            p.ErrorDataReceived += (o, e) => { if (e.Data != null) lock (k) k.AppendLine(e.Data); }; p.Start(); anak = p; p.BeginErrorReadLine(); if (masukan != null) p.StandardInput.Write(masukan); p.StandardInput.Close();
            char[] b = new char[256]; int n; while ((n = p.StandardOutput.Read(b, 0, b.Length)) > 0) for (int i = 0; i < n; i++)
                if (b[i] == '\r' || b[i] == '\n') { string s = baris.ToString().Trim(); baris.Length = 0; Match m = Regex.Match(s, @"(\d+(?:[.,]\d+)?)\s*%"); if (m.Success && s.StartsWith("[")) Maju(double.Parse(m.Groups[1].Value.Replace(',', '.'), CultureInfo.InvariantCulture) / 100); else if (s.Length > 0) lock (k) k.AppendLine(s); }
                else { baris.Append(b[i]); if (b[i] == '%' && baris.ToString().TrimStart().StartsWith("[")) { Match m = Regex.Match(baris.ToString(), @"(\d+(?:[.,]\d+)?)%"); if (m.Success) Maju(double.Parse(m.Groups[1].Value.Replace(',', '.'), CultureInfo.InvariantCulture) / 100); } }
            p.WaitForExit(); anak = null; if (baris.ToString().Trim().Length > 0) lock (k) k.AppendLine(baris.ToString()); string hasil; lock (k) hasil = k.ToString(); Catat(hasil.Length > 6000 ? hasil.Substring(0, 3000) + "\r\n...\r\n" + hasil.Substring(hasil.Length - 3000) : hasil); Periksa();
            if (p.ExitCode != 0 && !bebas) throw new Salah(string.Format(T("Langkah \"{0}\" gagal ({1}, kode {2}). Rinciannya ada di {3}", "Step \"{0}\" failed ({1}, code {2}). Details are in {3}"), langkah, alat, p.ExitCode, Catatan)); return hasil;
        }
    }
    string PowerShell(string skrip) { return Jalankan("powershell.exe", "-NoProfile -NonInteractive -OutputFormat Text -EncodedCommand " + Convert.ToBase64String(Encoding.Unicode.GetBytes("$ErrorActionPreference='Stop'; $ProgressPreference='SilentlyContinue'; try { " + skrip + " } catch { [Console]::Error.WriteLine($_.Exception.Message); exit 1 }"))); }
    static string Kutip(string s) { return "'" + s.Replace("'", "''") + "'"; }

    /* ---- Windows dari Microsoft ---- */
    static string Sha256(string jalur, Action<double> maju, Func<bool> batal)
    {
        using (SHA256 a = SHA256.Create()) using (FileStream f = new FileStream(jalur, FileMode.Open, FileAccess.Read, FileShare.Read, 1 << 20, FileOptions.SequentialScan)) { byte[] b = new byte[4 << 20]; long s = 0; int n; while ((n = f.Read(b, 0, b.Length)) > 0) { a.TransformBlock(b, 0, n, null, 0); s += n; maju((double)s / f.Length); if (batal()) throw new Dibatalkan(); } a.TransformFinalBlock(b, 0, 0); return BitConverter.ToString(a.Hash).Replace("-", "").ToLowerInvariant(); }
    }
    public string SiapkanEsd(string esd)
    {
        string jalur = esd ?? EsdDi(Folder), tanda = jalur + ".cocok";
        if (!File.Exists(jalur)) { if (esd != null) throw new Salah(T("Berkas Windows itu tidak ada.", "That Windows file does not exist.")); Unduh(jalur); }
        FileInfo i = new FileInfo(jalur); if (i.Length != ESD_N) throw new Salah(T("Berkas Windows ini bukan versi yang diuji (22000.318 ARM64). Pakai unduhan dari aplikasi ini.", "This Windows file is not the tested version (22000.318 ARM64). Use the download offered by this app."));
        if (esd == null && File.Exists(tanda) && File.ReadAllText(tanda) == ESD_SHA + i.LastWriteTimeUtc.Ticks) return jalur;
        Mulai(T("Memeriksa berkas Windows", "Checking the Windows file")); if (Sha256(jalur, Maju, () => Batalkan) != ESD_SHA) { if (esd == null) File.Delete(jalur); throw new Salah(T("Berkas Windows rusak atau bukan versi yang diuji. Ulangi supaya diunduh lagi.", "The Windows file is damaged or not the tested version. Start again to download it once more.")); }
        if (esd == null) File.WriteAllText(tanda, ESD_SHA + i.LastWriteTimeUtc.Ticks); return jalur;
    }
    void Unduh(string jalur)
    {
        Mulai(T("Mengunduh Windows 11 ARM64 dari Microsoft", "Downloading Windows 11 ARM64 from Microsoft")); string s = jalur + ".sebagian"; int gagal = 0; ServicePointManager.Expect100Continue = false;
        while (true)
        {
            long ada = File.Exists(s) ? new FileInfo(s).Length : 0; if (ada > ESD_N) { File.Delete(s); ada = 0; } if (ada == ESD_N) break;
            try
            {
                HttpWebRequest r = (HttpWebRequest)WebRequest.Create(ESD_URL); r.Timeout = r.ReadWriteTimeout = 30000; r.UserAgent = "WindowsRedmiS2"; if (ada > 0) r.AddRange(ada);
                using (HttpWebResponse j = (HttpWebResponse)r.GetResponse()) using (Stream m = j.GetResponseStream()) using (FileStream f = new FileStream(s, ada > 0 && j.StatusCode == HttpStatusCode.PartialContent ? FileMode.Append : FileMode.Create, FileAccess.Write))
                { byte[] b = new byte[1 << 18]; int n; long p = f.Position; Stopwatch w = Stopwatch.StartNew(); long awal = p; while ((n = m.Read(b, 0, b.Length)) > 0) { f.Write(b, 0, n); p += n; Periksa(); if (w.ElapsedMilliseconds > 0) { double laju = (p - awal) / (w.ElapsedMilliseconds / 1000.0); Lapor(langkah + string.Format(" ({0:N1} / {1:N1} GB, {2:N1} MB/s)", p / 1e9, ESD_N / 1e9, laju / 1e6), (double)p / ESD_N); } } gagal = 0; }
            }
            catch (Exception e) { if (!(e is WebException || e is IOException)) throw; Catat("unduh: " + e.Message); if (++gagal > 8) throw new Salah(T("Windows tidak bisa diunduh dari Microsoft: ", "Windows could not be downloaded from Microsoft: ") + e.Message); for (int i = 0; i < 25 * Math.Min(gagal, 6); i++) { Periksa(); Thread.Sleep(200); } }
        }
        File.Move(s, jalur);
    }

    /* ---- menyusun Windows di disk virtual ---- */
    static char[] HurufBebas(int n) { HashSet<char> ada = new HashSet<char>(DriveInfo.GetDrives().Select(d => char.ToUpperInvariant(d.Name[0]))); char[] r = "TUVWXYZMNOPQRSLKJIH".Where(c => !ada.Contains(c)).Take(n).ToArray(); if (r.Length < n) throw new Salah(T("Huruf drive di PC ini habis. Lepas beberapa disk dulu.", "This PC has no free drive letters. Disconnect some drives first.")); return r; }
    static byte[] Sumber(string nama) { using (Stream s = Assembly.GetExecutingAssembly().GetManifestResourceStream(nama)) using (MemoryStream m = new MemoryStream()) { s.CopyTo(m); return m.ToArray(); } }

    void Registry_(string berkas, string nama, Action<RegistryKey> isi)
    {
        Jalankan("reg.exe", "load HKLM\\" + nama + " \"" + berkas + "\"");
        try { using (RegistryKey k = Registry.LocalMachine.OpenSubKey(nama, true)) isi(k); }
        finally { GC.Collect(); GC.WaitForPendingFinalizers(); for (int i = 0; ; i++) try { bool b = Batalkan; Batalkan = false; try { Jalankan("reg.exe", "unload HKLM\\" + nama); } finally { Batalkan |= b; } break; } catch (Salah) { if (i > 20) throw; Thread.Sleep(500); } }
    }
    static void Angka(RegistryKey k, string kunci, string nama, int v) { using (RegistryKey s = k.CreateSubKey(kunci)) s.SetValue(nama, v, RegistryValueKind.DWord); }
    static void Kata(RegistryKey k, string kunci, string nama, string v) { using (RegistryKey s = k.CreateSubKey(kunci)) s.SetValue(nama, v, RegistryValueKind.String); }

    /* Driver ditandatangani di PC ini dengan kunci sekali pakai: kuncinya langsung dihapus, jadi tidak ada orang lain yang bisa membuat driver yang dipercaya HP itu. */
    static void Urai(string zip, string d, params string[] saja)
    {
        if (Directory.Exists(d)) Directory.Delete(d, true); Directory.CreateDirectory(d); using (ZipArchive z = new ZipArchive(new MemoryStream(zip.EndsWith(".lzma") ? Lzma.Urai(Sumber(zip)) : Sumber(zip)))) foreach (ZipArchiveEntry e in z.Entries) { if (saja.Length > 0 && !saja.Contains(e.FullName)) continue; string t = Path.Combine(d, e.FullName.Replace('/', '\\')); Directory.CreateDirectory(Path.GetDirectoryName(t)); using (Stream a = e.Open()) using (FileStream b = File.Create(t)) a.CopyTo(b); }
    }
    public void TandaTangani(string d, string gpu)      /* menaruh paket driver di folder d (dan driver GPU di folder gpu, kalau tidak null), lalu menandatangani semuanya dengan satu kunci */
    {
        Urai("driver.zip", d); if (gpu != null) Urai("gpu.lzma", gpu); string semua = Kutip(d) + (gpu == null ? "" : ", " + Kutip(gpu));
        PowerShell("$c = New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN=Driver Redmi S2 " + Guid.NewGuid().ToString("N").Substring(0, 8) + "' -KeyAlgorithm RSA -KeyLength 2048 -HashAlgorithm SHA256 -NotAfter (Get-Date).AddYears(20) -CertStoreLocation Cert:\\CurrentUser\\My; try { foreach ($f in Get-ChildItem -LiteralPath " + semua + " -Recurse -File | Where-Object { '.sys', '.dll', '.cat' -contains $_.Extension }) { $r = Set-AuthenticodeSignature -FilePath $f.FullName -Certificate $c -HashAlgorithm SHA256; if ($r.SignerCertificate.Thumbprint -ne $c.Thumbprint) { throw \"$($f.Name): $($r.StatusMessage)\" } }; foreach ($d in " + semua + ") { [IO.File]::WriteAllBytes((Join-Path $d 'ysl.cer'), $c.Export('Cert')) } } finally { Remove-Item \"Cert:\\CurrentUser\\My\\$($c.Thumbprint)\" -DeleteKey; Remove-Item \"Cert:\\CurrentUser\\CA\\$($c.Thumbprint)\" -ErrorAction SilentlyContinue }");
    }
    /* Tabel ACPI tambahan inilah yang membuat Windows melihat GPU-nya. Tanpa tabel ini drivernya tidak jalan dan Windows memakai driver layar bawaannya. */
    static string Teks(string berkas) { try { byte[] b = File.ReadAllBytes(berkas); return b.Length < 4096 ? Encoding.ASCII.GetString(b) : ""; } catch (IOException) { return ""; } catch (UnauthorizedAccessException) { return ""; } }
    static bool TabelKita(string win) { return Teks(win + @"\Windows\System32\acpitabl.dat").Contains("YSLG0001"); }
    public static bool AdaGpu(string win) { return TabelKita(win) || Teks(win + @"\ysl\gpu.txt").StartsWith("pasang"); }      /* sudah terpasang, atau dipilih tetapi belum dikerjakan Windows */
    void TaruhDriver(string win, bool gpu)
    {
        string d = win + @"\ysl\driver", g = win + @"\ysl\driver-gpu", perintah = win + @"\ysl\gpu.txt"; bool ada = AdaGpu(win); TandaTangani(d, gpu ? g : null); File.WriteAllBytes(win + @"\ysl\pasang.cmd", Sumber("pasang.cmd")); File.Delete(perintah);
        /* driver GPU tidak ikut DISM: pasang.cmd memasangnya sesudah Windows selesai disiapkan, jadi penyiapannya tidak pernah bergantung pada driver percobaan */
        if (gpu) File.WriteAllText(perintah, "pasang\r\n"); else if (ada) { Urai("gpu.lzma", g, "LEPAS-GPU.cmd", "ssdt-gpu.aml"); File.WriteAllText(perintah, "lepas\r\n"); Catat("driver GPU dilepas"); }
        /* tabelnya dicabut dulu, juga waktu memasang: driver yang sedang dipakai tidak pernah diganti waktu layarnya menyala. PASANG-GPU.cmd menaruhnya lagi, dan GPU baru dipakai di restart berikutnya */
        if ((gpu || ada) && TabelKita(win)) File.Delete(win + @"\Windows\System32\acpitabl.dat");
        Jalankan("dism.exe", "/English /Image:" + win + "\\ /Add-Driver \"/Driver:" + d + "\" /Recurse /ForceUnsigned \"/ScratchDir:" + Folder + "\" \"/LogPath:" + Path.Combine(Folder, "dism.log") + "\"");
    }
    void Bcd(string bcd, bool baru)
    {
        List<string> s = new List<string> { "testsigning on", "nointegritychecks off" }; if (baru) s.AddRange(new[] { "recoveryenabled no", "bootstatuspolicy ignoreallfailures", "sos on" });
        foreach (string x in s) Jalankan("bcdedit.exe", "/store \"" + bcd + "\" /set {default} " + x); if (baru) Jalankan("bcdedit.exe", "/store \"" + bcd + "\" /timeout 3");
    }

    void Setel(string win, string esp, string nama, bool gpu)
    {
        string cfg = win + @"\Windows\System32\config";
        Mulai(T("Menyetel Windows untuk Redmi S2", "Configuring Windows for the Redmi S2"));
        Registry_(cfg + @"\SYSTEM", "YSL_SYSTEM", k =>
        {
            Angka(k, @"ControlSet001\Services\sdbus\Parameters", "DisableUhsSupport", 1);          /* slot SD memakai 3 V; Windows tidak bisa memindahkannya ke 1,8 V */
            Angka(k, @"ControlSet001\Control\CrashControl", "AutoReboot", 0); Angka(k, @"ControlSet001\Control\CrashControl", "DisplayParameters", 1);
            Angka(k, @"ControlSet001\Control\Session Manager\Power", "HiberbootEnabled", 0); Angka(k, @"ControlSet001\Control\Power", "HibernateEnabled", 0);
        });
        Registry_(cfg + @"\SOFTWARE", "YSL_SOFTWARE", k =>
        {
            Angka(k, @"Policies\Microsoft\Windows\OOBE", "DisablePrivacyExperience", 1); Angka(k, @"Microsoft\Windows\CurrentVersion\OOBE", "BypassNRO", 1); Angka(k, @"Microsoft\Windows\CurrentVersion\Policies\System", "EnableFirstLogonAnimation", 0);
            foreach (string n in new[] { "ACSettingIndex", "DCSettingIndex" }) Angka(k, @"Policies\Microsoft\Power\PowerSettings\29F6C1DB-86DA-48C5-9FDB-F2B67B1F44DA", n, 0);      /* tidur tidak bisa dibangunkan di HP ini */
            Angka(k, @"Policies\Microsoft\Windows\WindowsUpdate", "TargetReleaseVersion", 1); Kata(k, @"Policies\Microsoft\Windows\WindowsUpdate", "TargetReleaseVersionInfo", "21H2"); Kata(k, @"Policies\Microsoft\Windows\WindowsUpdate", "ProductVersion", "Windows 11");      /* versi 24H2 ke atas tidak bisa boot di prosesor ini */
        });
        Registry_(win + @"\Users\Default\NTUSER.DAT", "YSL_USER", k => { Angka(k, @"SOFTWARE\Microsoft\TabletTip\1.7", "EnableDesktopModeAutoInvoke", 1); Angka(k, @"SOFTWARE\Microsoft\TabletTip\1.7", "TipbandDesiredVisibility", 1); });      /* keyboard layar muncul sendiri */

        /* tiga langkah sysprep tentang BCD gagal karena UEFI HP ini tidak menyimpan variabel, dan itu menghentikan penyiapan */
        string x = win + @"\Windows\System32\Sysprep\ActionFiles\Specialize.xml"; Jalankan("takeown.exe", "/F \"" + x + "\""); Jalankan("icacls.exe", "\"" + x + "\" /grant *S-1-5-32-544:F");
        string t = File.ReadAllText(x, new UTF8Encoding(false)); MatchCollection m = Regex.Matches(t, @"<imaging exclude=.*?</imaging>\s*", RegexOptions.Singleline); int buang = 0; foreach (Match b in m) if (b.Value.IndexOf("spbcd", StringComparison.OrdinalIgnoreCase) >= 0) { t = t.Replace(b.Value, ""); buang++; }
        if (buang != 3 || t.IndexOf("spbcd", StringComparison.OrdinalIgnoreCase) >= 0) throw new Salah(T("Susunan Windows ini lain dari yang diuji (Specialize.xml).", "This Windows build differs from the tested one (Specialize.xml).")); File.WriteAllBytes(x, new UTF8Encoding(false).GetBytes(t));

        string wilayah = CultureInfo.InstalledUICulture.Name; try { string g = CultureInfo.CurrentCulture.Name; if (g.Length > 0 && !CultureInfo.CurrentCulture.IsNeutralCulture) wilayah = g; } catch (CultureNotFoundException) { }
        string u = Encoding.UTF8.GetString(Sumber("unattend.xml")).Replace("{NAMA}", nama).Replace("{ZONA}", System.Security.SecurityElement.Escape(TimeZoneInfo.Local.Id)).Replace("{WILAYAH}", wilayah); Directory.CreateDirectory(win + @"\Windows\Panther"); File.WriteAllText(win + @"\Windows\Panther\unattend.xml", u, new UTF8Encoding(false));
        /* Android memasang partisi Windows sebagai penyimpanan biasa; tanpa ini pemindai medianya menelusuri 100 ribu berkas sistem setiap kali HP menyala */
        foreach (string n in new[] { "Windows", "Program Files", "Program Files (x86)", "Program Files (Arm)", "ProgramData" }) if (Directory.Exists(win + "\\" + n)) { string f = win + "\\" + n + @"\.nomedia"; File.WriteAllBytes(f, new byte[0]); File.SetAttributes(f, FileAttributes.Hidden); }
        Bcd(esp + @"\EFI\Microsoft\Boot\BCD", true); Mulai(T("Memasang driver Redmi S2", "Installing the Redmi S2 drivers")); TaruhDriver(win, gpu);
    }

    void Susun(string vhd, string esd, long mib, string nama, bool gpu)
    {
        Lepas(vhd); if (File.Exists(vhd)) File.Delete(vhd); char[] h = HurufBebas(2); string w = h[0] + ":", e = h[1] + ":"; bool terpasang = false;
        try
        {
            Mulai(T("Menyiapkan disk virtual", "Preparing the virtual disk")); string info = Jalankan("dism.exe", "/English /Get-ImageInfo \"/ImageFile:" + esd + "\" /Index:6"); if (!Regex.IsMatch(info, @"Edition : Professional\b") || !info.Contains("Architecture : arm64") || !Regex.IsMatch(info, @"ServicePack Build : 318\b")) throw new Salah(T("Isi berkas Windows tidak sesuai.", "The Windows file has unexpected contents."));
            terpasang = true; Jalankan("diskpart.exe", "", false, string.Format("create vdisk file=\"{0}\" maximum={1} type=expandable\r\nattach vdisk\r\nconvert gpt\r\ncreate partition efi size=300\r\nformat quick fs=fat32 label=\"ESP_SD\"\r\nassign letter={2}\r\ncreate partition primary\r\nformat quick fs=ntfs label=\"WINDOWS_SD\"\r\nassign letter={3}\r\nexit\r\n", vhd, mib, h[1], h[0]));
            int disk = NomorVhd(vhd); foreach (string x in new[] { w, e }) if (Cakram.NomorDisk(@"\\.\" + x) != disk) throw new Salah(T("Disk virtual tidak bisa disiapkan. Restart PC lalu coba lagi.", "The virtual disk could not be prepared. Restart the PC and try again."));
            Mulai(T("Memasang Windows (10 sampai 20 menit)", "Installing Windows (10 to 20 minutes)")); Jalankan("dism.exe", "/English /Apply-Image \"/ImageFile:" + esd + "\" /Index:6 /ApplyDir:" + w + "\\ /Compact \"/ScratchDir:" + Folder + "\" \"/LogPath:" + Path.Combine(Folder, "dism.log") + "\"");
            Jalankan("bcdboot.exe", w + "\\Windows /s " + e + " /f UEFI"); Setel(w, e, nama, gpu); PowerShell("Write-VolumeCache -DriveLetter " + h[0]);
        }
        finally { if (terpasang) { bool b = Batalkan; Batalkan = false; try { foreach (char x in h) if (Cakram.NomorDisk(@"\\.\" + x + ":") >= 0) Jalankan("mountvol.exe", x + ": /D", true); Lepas(vhd); } finally { Batalkan |= b; } } }
    }
    int NomorVhd(string vhd) { int n; if (!int.TryParse(PowerShell("$i = Get-DiskImage -ImagePath " + Kutip(vhd) + "; $d = Get-Disk -Number $i.Number; if ($d.BusType -ne 'File Backed Virtual' -or $d.IsBoot -or $d.IsSystem) { throw 'bukan disk virtual' }; $d.Number").Trim(), out n)) throw new Salah(T("Disk virtual tidak terbaca.", "The virtual disk cannot be read.")); return n; }
    void Lepas(string vhd) { if (File.Exists(vhd)) PowerShell("if ((Get-DiskImage -ImagePath " + Kutip(vhd) + ").Attached) { Dismount-DiskImage -ImagePath " + Kutip(vhd) + " | Out-Null }"); }

    /* ---- isi yang perlu ditulis: butir 64 KiB yang memuat klaster terpakai ---- */
    sealed class Potongan { public long A, Z; }
    static List<Potongan> Terpakai(Cakram c, out long berkas)
    {
        byte[] k = c.Baca(0, MIB), h = B.Potong(k, 512, 512); if (B.Teks(h, 0, 8) != "EFI PART") throw new Salah(T("Disk virtual rusak (tabel partisi).", "The virtual disk is damaged (partition table).")); List<Potongan> r = new List<Potongan>(); long a0 = (long)B.U64(h, 72) * 512; int n = (int)B.U32(h, 80), s = (int)B.U32(h, 84); berkas = 0;
        for (int i = 0; i < n; i++)
        {
            byte[] e = B.Potong(k, a0 + (long)i * s, s); if (e.Take(16).All(x => x == 0)) continue; long a = (long)B.U64(e, 32) * 512, z = ((long)B.U64(e, 40) + 1) * 512; string jenis = BitConverter.ToString(e, 0, 16).Replace("-", "").ToLowerInvariant();
            if (jenis != "a2a0d0ebe5b9334487c068b6b72699c7") { r.Add(new Potongan { A = a / BUTIR * BUTIR, Z = z }); continue; }
            int klaster; byte[] peta = PetaNtfs(c, a, out klaster); int per = BUTIR / klaster / 8; if (per < 1 || a % BUTIR != 0) throw new Salah(T("Ukuran klaster disk virtual tidak didukung.", "Unsupported cluster size on the virtual disk."));
            for (int j = 0; j < peta.Length; j += per) { bool ada = false; for (int q = j; q < j + per && q < peta.Length; q++) if (peta[q] != 0) { ada = true; for (int v = peta[q]; v != 0; v &= v - 1) berkas += klaster; } if (ada) r.Add(new Potongan { A = a + (long)(j / per) * BUTIR, Z = Math.Min(a + (long)(j / per + 1) * BUTIR, z) }); }
            r.Add(new Potongan { A = (z - 1) / BUTIR * BUTIR, Z = z });      /* sektor boot cadangan */
        }
        List<Potongan> g = new List<Potongan>(); foreach (Potongan p in r.OrderBy(x => x.A)) { if (p.Z <= MIB) continue; long a = Math.Max(p.A, MIB); if (g.Count > 0 && a <= g[g.Count - 1].Z + BUTIR) g[g.Count - 1].Z = Math.Max(g[g.Count - 1].Z, p.Z); else g.Add(new Potongan { A = a, Z = p.Z }); }
        return g;      /* celah kecil ikut ditulis: lebih cepat daripada perintah baru */
    }
    static IEnumerable<KeyValuePair<long, int>> Butir(List<Potongan> p) { foreach (Potongan x in p) for (long o = x.A; o < x.Z;) { int n = (int)Math.Min(x.Z - o, POTONG - o % POTONG); yield return new KeyValuePair<long, int>(o, n); o += n; } }      /* rata 4 MiB, sesuai blok hapus kartu */
    static byte[] PetaNtfs(Cakram c, long awal, out int klaster)      /* $Bitmap: rekaman MFT nomor 6 */
    {
        byte[] b = c.Baca(awal, 4096); if (B.Teks(b, 3, 8) != "NTFS    ") throw new Salah(T("Partisi Windows di disk virtual rusak.", "The Windows partition on the virtual disk is damaged.")); klaster = BitConverter.ToUInt16(b, 11) * (b[13] <= 128 ? b[13] : 1 << (256 - b[13])); int r = (sbyte)b[64]; r = r > 0 ? r * klaster : 1 << -r;
        long o = awal + (long)B.U64(b, 48) * klaster + 6L * r; byte[] m = B.Potong(c.Baca(o & ~4095L, 8192), o & 4095, r); if (B.Teks(m, 0, 4) != "FILE") throw new Salah("$MFT"); int usa = BitConverter.ToUInt16(m, 4), nu = BitConverter.ToUInt16(m, 6);
        for (int i = 1; i < nu; i++) { m[512 * i - 2] = m[usa + 2 * i]; m[512 * i - 1] = m[usa + 2 * i + 1]; }
        int p = BitConverter.ToUInt16(m, 20); while (B.U32(m, p) != 0x80 || m[p + 9] != 0) { if (B.U32(m, p) == 0xFFFFFFFF) throw new Salah("$Bitmap"); p += (int)B.U32(m, p + 4); }
        if (m[p + 8] != 1) throw new Salah("$Bitmap"); long panjang = (long)B.U64(m, p + 48), lcn = 0; MemoryStream isi = new MemoryStream(); int q = p + BitConverter.ToUInt16(m, p + 32);
        while (m[q] != 0) { int x = m[q] & 15, y = m[q] >> 4; long jml = 0, geser = 0; for (int i = 0; i < x; i++) jml |= (long)m[q + 1 + i] << 8 * i; for (int i = 0; i < y; i++) geser |= (long)m[q + 1 + x + i] << 8 * i; if (y > 0 && y < 8 && (m[q + x + y] & 0x80) != 0) geser -= 1L << 8 * y; lcn += geser; byte[] d = c.Baca(awal + lcn * klaster, checked((int)(jml * klaster))); isi.Write(d, 0, d.Length); q += 1 + x + y; }
        return B.Potong(isi.ToArray(), 0, panjang);
    }

    /* Tabel partisi ditulis paling akhir, jadi kartu yang prosesnya terputus terlihat kosong, bukan terlihat jadi padahal rusak. GPT cadangan dipindah ke ujung kartu yang sebenarnya. */
    static byte[] KepalaGpt(byte[] k, long ukuran, out byte[] ekor)
    {
        byte[] m = (byte[])k.Clone(), h = B.Potong(m, 512, 512); int n = (int)(B.U32(h, 80) * B.U32(h, 84)), hn = (int)B.U32(h, 12); long akhir = ukuran / 512 - 1; byte[] isi = B.Potong(m, (long)B.U64(h, 72) * 512, n); int blok = (n + 511) / 512;
        Buffer.BlockCopy(BitConverter.GetBytes(akhir), 0, h, 32, 8); Buffer.BlockCopy(BitConverter.GetBytes(akhir - blok - 1), 0, h, 48, 8); B.Tulis(h, 88, B.Crc(isi)); B.Tulis(h, 16, 0); B.Tulis(h, 16, B.Crc(B.Potong(h, 0, hn))); Buffer.BlockCopy(h, 0, m, 512, 512); B.Tulis(m, 446 + 12, (uint)Math.Min(akhir, 0xFFFFFFFF));
        byte[] c = (byte[])h.Clone(); Buffer.BlockCopy(BitConverter.GetBytes(akhir), 0, c, 24, 8); Buffer.BlockCopy(BitConverter.GetBytes(1L), 0, c, 32, 8); Buffer.BlockCopy(BitConverter.GetBytes(akhir - blok), 0, c, 72, 8); B.Tulis(c, 16, 0); B.Tulis(c, 16, B.Crc(B.Potong(c, 0, hn)));
        ekor = new byte[(blok + 1) * 512]; Buffer.BlockCopy(isi, 0, ekor, 0, n); Buffer.BlockCopy(c, 0, ekor, blok * 512, 512); return m;
    }
    static List<Cakram> KunciVolume(int nomor)
    {
        List<Cakram> r = new List<Cakram>(); foreach (DriveInfo d in DriveInfo.GetDrives()) { string v = @"\\.\" + d.Name.Substring(0, 2); if (Cakram.NomorDisk(v) != nomor) continue; Cakram c = new Cakram(v, true); r.Add(c); bool ok = false; for (int i = 0; i < 20 && !ok; i++) { ok = c.Kendali(0x90018, null, null); if (!ok) Thread.Sleep(300); } c.Kendali(0x90020, null, null); }
        return r;
    }
    void Tulis(string vhd, KartuSd kartu)
    {
        Mulai(T("Menghapus isi kartu", "Erasing the card")); Pastikan(kartu); PowerShell("$d = Get-Disk -Number " + kartu.Nomor + "; if ($d.IsReadOnly) { throw 'write protected' }; if ($d.PartitionStyle -ne 'RAW') { Clear-Disk -InputObject $d -RemoveData -RemoveOEM -Confirm:$false }; Update-HostStorageCache"); Thread.Sleep(1500);
        PowerShell("Mount-DiskImage -ImagePath " + Kutip(vhd) + " -NoDriveLetter -Access ReadOnly | Out-Null; Update-HostStorageCache"); List<Cakram> terkunci = new List<Cakram>();
        try
        {
            using (Cakram a = new Cakram(@"\\.\PhysicalDrive" + NomorVhd(vhd), false))
            {
                Pastikan(kartu); terkunci = KunciVolume(kartu.Nomor);
                using (Cakram b = new Cakram(@"\\.\PhysicalDrive" + kartu.Nomor, true))
                {
                    if (b.Ukuran != kartu.Ukuran || a.Ukuran > b.Ukuran) throw new Salah(T("Kartunya berubah. Ulangi dari awal.", "The card has changed. Start again.")); long berkas; List<Potongan> p = Terpakai(a, out berkas); byte[] ekor, kepala = KepalaGpt(a.Baca(0, MIB), b.Ukuran, out ekor); long total = p.Sum(x => x.Z - x.A), sudah = 0; List<uint> sidik = new List<uint>(); byte[] isi = new byte[POTONG]; Catat(string.Format("perlu ditulis {0:N0} byte dalam {1} bagian, terpakai {2:N0}", total, p.Count, berkas));
                    Mulai(T("Menulis ke kartu", "Writing to the card")); b.Tulis(0, new byte[MIB], 0, MIB); Stopwatch w = Stopwatch.StartNew(); Action<string> laju = s => { double d = w.Elapsed.TotalSeconds, v = sudah / Math.Max(d, 0.001); Lapor(string.Format(T("{0} ({1:N1} dari {2:N1} GB, {3:N1} MB/s, sisa {4})", "{0} ({1:N1} of {2:N1} GB, {3:N1} MB/s, {4} left)"), s, sudah / 1e9, total / 1e9, v / 1e6, d < 5 ? "..." : Sisa((total - sudah) / v)), (double)sudah / total); };
                    foreach (KeyValuePair<long, int> x in Butir(p)) { long o = x.Key; int n = x.Value; a.Baca(o, isi, n); b.Tulis(o, isi, 0, n); sidik.Add(CrcSebagian(isi, n)); sudah += n; Periksa(); laju(langkah); }
                    b.Tulis(b.Ukuran - ekor.Length, ekor, 0, ekor.Length); b.Kendali(0x70140, null, null);
                    Mulai(T("Membaca ulang kartu", "Reading the card back")); w.Restart(); sudah = 0; int i = 0, ulang = 0;
                    foreach (KeyValuePair<long, int> x in Butir(p)) { long o = x.Key; int n = x.Value; for (int k = 0; ; k++) { b.Baca(o, isi, n); if (CrcSebagian(isi, n) == sidik[i]) break; Catat("beda di " + o); if (k == 3 || ++ulang > 50) throw new Salah(T("Kartu ini tidak menyimpan data dengan benar. Kemungkinan kartunya rusak atau palsu, pakai kartu lain.", "This card does not store data correctly. It is probably damaged or fake, use another card.")); a.Baca(o, isi, n); b.Tulis(o, isi, 0, n); } i++; sudah += n; Periksa(); laju(langkah); }
                    if (!B.Sama(b.Baca(b.Ukuran - ekor.Length, ekor.Length), ekor)) throw new Salah(T("Ujung kartu tidak bisa ditulis. Kemungkinan ukuran kartunya palsu.", "The end of the card cannot be written. Its size is probably fake.")); b.Tulis(0, kepala, 0, MIB); if (!B.Sama(b.Baca(0, MIB), kepala)) throw new Salah(T("Tabel partisi kartu tidak tersimpan.", "The card's partition table was not saved.")); b.Kendali(0x70140, null, null);
                }
            }
        }
        finally { foreach (Cakram c in terkunci) c.Dispose(); bool b = Batalkan; Batalkan = false; try { Lepas(vhd); } finally { Batalkan |= b; } }
        if (!kartu.Maya) Keluarkan(kartu.Nomor);
    }
    /* untuk uji: bagian yang akan ditulis dari sebuah image, dan tabel partisi untuk kartu berukuran lain */
    public static void Uraikan(string image, long ukuran, string keluar) { using (Cakram a = new Cakram(image, false)) { long n; List<Potongan> p = Terpakai(a, out n); File.WriteAllLines(keluar, p.Select(x => x.A + " " + (x.Z - x.A))); byte[] e, k = KepalaGpt(a.Baca(0, MIB), ukuran, out e); File.WriteAllBytes(keluar + ".kepala", k); File.WriteAllBytes(keluar + ".ekor", e); } }
    static uint CrcSebagian(byte[] b, int n) { ulong j = 1469598103934665603; for (int i = 0; i + 8 <= n; i += 8) j = (j << 5 | j >> 59) * 1099511628211 ^ BitConverter.ToUInt64(b, i); return (uint)(j ^ j >> 32); }
    static string Sisa(double d) { return d < 90 ? string.Format(T("{0:N0} detik", "{0:N0} s"), d) : string.Format(T("{0:N0} menit", "{0:N0} min"), d / 60); }
    void Keluarkan(int nomor) { Thread.Sleep(3000); List<Cakram> v = null; try { v = KunciVolume(nomor); foreach (Cakram c in v) { c.Kendali(0x2D4804, new byte[1], null); c.Kendali(0x2D4808, null, null); } } catch (IOException e) { Catat("keluarkan: " + e.Message); } finally { if (v != null) foreach (Cakram c in v) c.Dispose(); } }

    void Pastikan(KartuSd k) { KartuSd s = KartuSd.Cari(k.Maya).FirstOrDefault(x => x.Nomor == k.Nomor); if (s == null || s.Ukuran != k.Ukuran || s.Nama != k.Nama || s.Maya != k.Maya) throw new Salah(T("Kartu yang dipilih sudah tidak terpasang. Pilih lagi.", "The selected card is no longer connected. Select it again.")); }

    /* Seluruh pekerjaan. esd null = pakai unduhan di folder kerja, atau unduh dulu. */
    public void Buat(KartuSd kartu, string esd, string nama, bool gpu)
    {
        if (!Admin) throw new Salah(T("Butuh hak administrator.", "Administrator rights are required.")); if (!NamaSah(nama)) throw new Salah(T("Nama akun hanya boleh huruf, angka, spasi, garis bawah dan tanda hubung, paling panjang 20.", "The account name may only use letters, digits, spaces, underscores and hyphens, at most 20."));
        if (kartu.Ukuran < KARTU_MIN) throw new Salah(T("Kartunya terlalu kecil. Pakai kartu 32 GB atau lebih.", "The card is too small. Use a card of 32 GB or more.")); if (kartu.Terkunci) throw new Salah(T("Kartunya terkunci. Geser saklar kecil di sisi adaptor SD, lalu pasang lagi.", "The card is write-protected. Slide the small switch on the side of the SD adapter, then insert it again.")); Pastikan(kartu);
        long bebas = new DriveInfo(Path.GetPathRoot(Path.GetFullPath(Folder))).AvailableFreeSpace, perlu = RUANG + (esd == null && !File.Exists(EsdDi(Folder)) ? ESD_N : 0); if (bebas < perlu) throw new Salah(string.Format(T("Ruang kosong di {0} kurang: butuh {1:N0} GB, ada {2:N0} GB.", "Not enough free space on {0}: {1:N0} GB needed, {2:N0} GB available."), Path.GetPathRoot(Path.GetFullPath(Folder)), perlu / 1e9, bebas / 1e9));
        Catat("kartu: disk " + kartu.Nomor + ", " + kartu); string e = SiapkanEsd(esd), vhd = Path.Combine(Folder, "windows-redmi-s2.vhdx"); try { Susun(vhd, e, kartu.Ukuran / MIB, nama, gpu); Tulis(vhd, kartu); } finally { try { File.Delete(vhd); } catch (IOException x) { Catat("vhdx: " + x.Message); } }
        Catat("SELESAI"); Lapor(T("Selesai", "Done"), 1);
    }

    /* Kartu yang sudah berisi Windows: hanya drivernya yang diganti. Windows memasangnya sendiri saat HP menyala lagi. */
    public void PerbaruiDriver(KartuSd kartu, bool gpu)
    {
        if (!Admin) throw new Salah(T("Butuh hak administrator.", "Administrator rights are required.")); Pastikan(kartu); Mulai(T("Mencari Windows di kartu", "Looking for Windows on the card")); string w = kartu.Huruf.FirstOrDefault(h => File.Exists(h + @"\Windows\System32\ntoskrnl.exe") && File.Exists(h + @"\Windows\System32\config\SYSTEM")); if (w == null) throw new Salah(T("Di kartu ini tidak ada Windows. Buat kartunya dulu.", "There is no Windows on this card. Create the card first."));
        ushort mesin; using (FileStream f = File.OpenRead(w + @"\Windows\System32\ntoskrnl.exe")) { byte[] b = new byte[1024]; f.Read(b, 0, 1024); mesin = BitConverter.ToUInt16(b, BitConverter.ToInt32(b, 60) + 4); } if (mesin != 0xAA64) throw new Salah(T("Windows di kartu ini bukan ARM64.", "The Windows on this card is not ARM64."));
        Mulai(T("Memasang driver ke kartu", "Installing the drivers on the card")); TaruhDriver(w, gpu);
        Registry_(w + @"\Windows\System32\config\SYSTEM", "YSL_SYSTEM", k =>
        {
            int s = 1; using (RegistryKey q = k.OpenSubKey("Select")) if (q != null) s = Convert.ToInt32(q.GetValue("Current", 1)); string l = string.Format(@"ControlSet{0:000}\Services\YslPasang", s);      /* layanan sekali jalan; pasang.cmd menghapusnya sendiri */
            Angka(k, l, "Type", 16); Angka(k, l, "Start", 2); Angka(k, l, "ErrorControl", 0); using (RegistryKey q = k.CreateSubKey(l)) q.SetValue("ImagePath", @"%SystemRoot%\System32\cmd.exe /c start """" /b cmd.exe /c C:\ysl\pasang.cmd", RegistryValueKind.ExpandString); Kata(k, l, "ObjectName", "LocalSystem");
        });
        char h2 = HurufBebas(1)[0]; bool pasang = false;
        try { PowerShell("$p = @(Get-Partition -DiskNumber " + kartu.Nomor + " | Where-Object Type -eq 'System'); if ($p.Count -ne 1) { throw 'partisi EFI tidak ketemu' }; $v = @($p[0].AccessPaths | Where-Object { $_ -like '\\\\?\\Volume{*' })[0]; & mountvol.exe '" + h2 + ":' $v; if ($LASTEXITCODE) { throw 'mountvol' }"); pasang = true; Bcd(h2 + @":\EFI\Microsoft\Boot\BCD", false); }
        finally { if (pasang) Jalankan("mountvol.exe", h2 + ": /D", true); }
        PowerShell("Write-VolumeCache -DriveLetter " + w[0]); if (!kartu.Maya) Keluarkan(kartu.Nomor); Catat("SELESAI"); Lapor(T("Selesai", "Done"), 1);
    }
}
