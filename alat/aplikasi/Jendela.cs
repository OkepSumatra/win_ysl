/* Jendela aplikasi: 1. membuat kartu SD Windows, 2. menambahkan menu ke boot.img. Dan mode tanpa jendela untuk skrip serta uji. */
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;

static class Rupa
{
    public static readonly Color ABU = Color.FromArgb(96, 96, 96), MERAH = Color.FromArgb(178, 34, 34), HIJAU = Color.FromArgb(16, 110, 60); public const int LEBAR = 592;
    public static string T(string id, string en) { return B.T(id, en); }
    public static Button Tombol(string t) { return new Button { Text = t, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Padding = new Padding(10, 4, 10, 4), Margin = new Padding(0, 0, 8, 0), FlatStyle = FlatStyle.System }; }
    public static Label Tulisan(string t) { return new Label { Text = t, AutoSize = true, Margin = new Padding(0), UseMnemonic = false }; }
    public static Label Judul(string t) { return new Label { Text = t, AutoSize = true, Margin = new Padding(-3, 0, 0, 4), UseMnemonic = false, Font = new Font("Segoe UI Semibold", 14f) }; }
    public static Label Redup(string t, int bawah) { return new Label { Text = t, AutoSize = true, Margin = new Padding(0, 0, 0, bawah), UseMnemonic = false, ForeColor = ABU, MaximumSize = new Size(LEBAR, 0) }; }
    public static ProgressBar Maju() { return new ProgressBar { Style = ProgressBarStyle.Marquee, MarqueeAnimationSpeed = 25, Dock = DockStyle.Top, Height = 6, Margin = new Padding(0, 0, 0, 12), Visible = false, Maximum = 1000 }; }
    public static TableLayoutPanel Susun(params Control[] baris)
    {
        TableLayoutPanel t = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(20, 18, 20, 12), ColumnCount = 1, RowCount = baris.Length + 1, BackColor = Color.White }; t.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        for (int i = 0; i < baris.Length; i++) { t.RowStyles.Add(new RowStyle(SizeType.AutoSize)); t.Controls.Add(baris[i], 0, i); } t.RowStyles.Add(new RowStyle(SizeType.Percent, 100)); return t;
    }
}

/* ================= tab 1: kartu SD ================= */
sealed class TabKartu : TabPage
{
    readonly ComboBox kartu = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 380, Margin = new Padding(0, 0, 8, 0) }, sumber = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 468, Margin = new Padding(0, 0, 0, 0) }; readonly TextBox nama = new TextBox { Text = "Redmi", Width = 180, MaxLength = 20, Margin = new Padding(0) };
    readonly Button segar = Rupa.Tombol(B.T("Segarkan", "Refresh")), buat = Rupa.Tombol(B.T("Buat kartu SD", "Create SD card")), driver = Rupa.Tombol(B.T("Pasang driver saja", "Install drivers only")), batal = Rupa.Tombol(B.T("Batalkan", "Cancel")), ubah = Rupa.Tombol(B.T("Ubah…", "Change…"));
    readonly Label kabar = Rupa.Redup("", 8), lanjut = Rupa.Redup("", 0), folderTeks = Rupa.Tulisan(""); readonly ProgressBar maju = Rupa.Maju(); string folder, esd; bool sibuk; PembuatKartu mesin;
    readonly CheckBox gpu = new CheckBox { Text = B.T("Pasang driver GPU Adreno 506 (percobaan)", "Install the Adreno 506 GPU driver (experimental)"), AutoSize = true, Margin = new Padding(0), UseMnemonic = false }; public Action<bool> SaatSibuk = delegate { };
    static string T(string id, string en) { return B.T(id, en); }
    public bool Sibuk { get { return sibuk; } }

    public TabKartu()
    {
        Text = T("1. Kartu SD", "1. SD card"); folder = FolderBawaan(); TableLayoutPanel isi = new TableLayoutPanel { AutoSize = true, ColumnCount = 2, RowCount = 5, Margin = new Padding(0, 0, 0, 14), Dock = DockStyle.Top }; isi.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 96)); isi.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        Action<int, string, Control[]> baris = (i, t, c) => { isi.RowStyles.Add(new RowStyle(SizeType.Absolute, 38)); Label k = Rupa.Tulisan(t); k.ForeColor = Rupa.ABU; k.Anchor = AnchorStyles.Left; FlowLayoutPanel f = new FlowLayoutPanel { AutoSize = true, WrapContents = false, Margin = new Padding(0), Anchor = AnchorStyles.Left }; foreach (Control x in c) { x.Anchor = AnchorStyles.Left; f.Controls.Add(x); } isi.Controls.Add(k, 0, i); isi.Controls.Add(f, 1, i); };
        folderTeks.Margin = new Padding(0, 0, 10, 0); baris(0, T("Kartu SD", "SD card"), new Control[] { kartu, segar }); baris(1, "Windows", new Control[] { sumber }); baris(2, T("Nama akun", "Account name"), new Control[] { nama }); baris(3, T("Folder kerja", "Work folder"), new Control[] { folderTeks, ubah }); baris(4, "GPU", new Control[] { gpu });
        new ToolTip { AutoPopDelay = 20000 }.SetToolTip(gpu, T("Tampilan, video, dan program 3D memakai GPU HP. Butuh boot.img yang dibuat dengan versi aplikasi ini.\r\nKalau gagal dua kali, Windows kembali ke driver layar bawaannya.", "The desktop, video and 3D programs use the phone's GPU. Needs a boot.img made with this version of the app.\r\nIf it fails twice, Windows goes back to its own display driver."));
        kartu.SelectedIndexChanged += delegate { KartuSd k = kartu.SelectedItem as KartuSd; string w = k == null || sibuk ? null : k.Huruf.FirstOrDefault(h => File.Exists(h + @"\Windows\System32\ntoskrnl.exe")); if (w != null) gpu.Checked = PembuatKartu.AdaGpu(w); };
        FlowLayoutPanel tombol = new FlowLayoutPanel { AutoSize = true, WrapContents = false, Margin = new Padding(0, 0, 0, 14) }; tombol.Controls.Add(buat); tombol.Controls.Add(driver); tombol.Controls.Add(batal); batal.Visible = false;
        Controls.Add(Rupa.Susun(Rupa.Judul(T("Buat kartu SD berisi Windows 11", "Create an SD card with Windows 11")), Rupa.Redup(T("Pasang kartu SD ke pembaca kartu di PC ini, HP tidak perlu disambungkan. Semua isi kartu dihapus, lalu Windows dan semua driver Redmi S2 dipasang ke sana.", "Put the SD card in this PC's card reader, the phone does not need to be connected. Everything on the card is erased, then Windows and all Redmi S2 drivers are installed on it."), 14), isi, tombol, maju, kabar, lanjut));
        segar.Click += delegate { CariKartu(); }; ubah.Click += delegate { using (FolderBrowserDialog d = new FolderBrowserDialog { Description = T("Folder kerja: butuh sekitar 20 GB kosong, isinya bisa dihapus setelah selesai.", "Work folder: about 20 GB of free space, its contents can be deleted afterwards."), SelectedPath = Directory.Exists(folder) ? folder : Path.GetPathRoot(folder) }) if (d.ShowDialog(FindForm()) == DialogResult.OK) { folder = Path.GetFileName(d.SelectedPath) == "WindowsRedmiS2" ? d.SelectedPath : Path.Combine(d.SelectedPath, "WindowsRedmiS2"); IsiSumber(); } };
        sumber.SelectedIndexChanged += delegate { if (sumber.SelectedIndex == sumber.Items.Count - 1 && !mengisi) PilihEsd(); }; buat.Click += delegate { Tanya(true); }; driver.Click += delegate { Tanya(false); };
        batal.Click += delegate { if (mesin != null && MessageBox.Show(FindForm(), T("Hentikan? Kartunya harus dibuat ulang dari awal.", "Stop? The card will have to be created again from the start."), Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) == DialogResult.Yes) { Kabar(T("Menghentikan…", "Stopping…"), Rupa.ABU); mesin.HentikanAnak(); } };
        IsiSumber(); CariKartu();
    }

    static string FolderBawaan() { DriveInfo d = DriveInfo.GetDrives().Where(x => { try { return x.DriveType == DriveType.Fixed && x.IsReady && x.DriveFormat == "NTFS"; } catch (IOException) { return false; } }).OrderByDescending(x => x.AvailableFreeSpace).FirstOrDefault(); return Path.Combine(d == null ? Path.GetTempPath() : d.Name, "WindowsRedmiS2"); }
    bool mengisi;
    void IsiSumber()
    {
        mengisi = true; folderTeks.Text = folder; sumber.Items.Clear(); sumber.Items.Add(File.Exists(PembuatKartu.EsdDi(folder)) ? T("Windows 11 ARM64, sudah terunduh", "Windows 11 ARM64, already downloaded") : T("Unduh Windows 11 ARM64 dari Microsoft (3,9 GB)", "Download Windows 11 ARM64 from Microsoft (3.9 GB)"));
        if (esd != null) sumber.Items.Add(Path.GetFileName(esd)); sumber.Items.Add(T("Pilih berkas .esd yang sudah ada…", "Choose an existing .esd file…")); sumber.SelectedIndex = esd != null ? 1 : 0; mengisi = false;
    }
    void PilihEsd() { using (OpenFileDialog d = new OpenFileDialog { Filter = "Windows ESD|*.esd" }) if (d.ShowDialog(FindForm()) == DialogResult.OK) { if (new FileInfo(d.FileName).Length == PembuatKartu.ESD_N) esd = d.FileName; else Kabar(T("Berkas itu bukan versi yang diuji (22000.318 ARM64, 3.918.917.243 byte).", "That file is not the tested version (22000.318 ARM64, 3,918,917,243 bytes)."), Rupa.MERAH); } IsiSumber(); }
    void Kabar(string t, Color w) { kabar.Text = t; kabar.ForeColor = w; }
    async void CariKartu()
    {
        if (sibuk) return; segar.Enabled = false; try { List<KartuSd> k = await Task.Run(() => KartuSd.Cari(false)); kartu.Items.Clear(); foreach (KartuSd x in k) kartu.Items.Add(x); if (k.Count > 0) kartu.SelectedIndex = 0; if (!sibuk && lanjut.Text.Length == 0) Kabar(k.Count > 0 ? "" : T("Belum ada kartu SD. Pasang ke pembaca kartu, lalu klik Segarkan.", "No SD card found. Insert it in the card reader, then click Refresh."), Rupa.ABU); }
        catch (Exception e) { Kabar(Kerja.Pesan(e), Rupa.MERAH); }
        segar.Enabled = true; buat.Enabled = driver.Enabled = kartu.Items.Count > 0 && !sibuk;
    }

    void Tanya(bool baru)
    {
        KartuSd k = kartu.SelectedItem as KartuSd; if (sibuk || k == null) return; string n = nama.Text.Trim(); lanjut.Text = "";
        if (baru && k.Ukuran < PembuatKartu.KARTU_MIN) { Kabar(T("Kartunya terlalu kecil. Pakai kartu 32 GB atau lebih.", "The card is too small. Use a card of 32 GB or more."), Rupa.MERAH); return; } if (baru && !PembuatKartu.NamaSah(n)) { Kabar(T("Nama akun hanya boleh huruf, angka, spasi, garis bawah dan tanda hubung.", "The account name may only use letters, digits, spaces, underscores and hyphens."), Rupa.MERAH); nama.Focus(); return; }
        if (MessageBox.Show(FindForm(), baru ? string.Format(T("SEMUA ISI kartu ini akan dihapus dan tidak bisa dikembalikan:\r\n\r\n{0}\r\n\r\nLanjutkan?", "EVERYTHING on this card will be erased and cannot be recovered:\r\n\r\n{0}\r\n\r\nContinue?"), k) : string.Format(T("Pasang driver ke Windows yang sudah ada di kartu ini? Isi kartunya tidak dihapus.\r\n\r\n{0}", "Install the drivers into the Windows already on this card? Nothing on the card is erased.\r\n\r\n{0}"), k) + (!gpu.Checked && k.Huruf.Any(PembuatKartu.AdaGpu) ? T("\r\n\r\nDriver GPU akan dilepas dari Windows di kartu ini.", "\r\n\r\nThe GPU driver will be removed from the Windows on this card.") : ""), "Windows Redmi S2", MessageBoxButtons.YesNo, baru ? MessageBoxIcon.Warning : MessageBoxIcon.Question, baru ? MessageBoxDefaultButton.Button2 : MessageBoxDefaultButton.Button1) != DialogResult.Yes) return;
        string e = esd != null && sumber.SelectedIndex == 1 ? esd : null; if (PembuatKartu.Admin) { Jalan(k, baru, e, n, folder, gpu.Checked); return; }
        /* hak administrator hanya diminta untuk bagian ini */
        string arg = string.Join(" ", new[] { "--kartu", baru ? "baru" : "driver", k.Nomor.ToString(), k.Ukuran.ToString(), B64(k.Nama), B64(e ?? ""), B64(n), B64(folder), B.Indonesia ? "id" : "en", gpu.Checked ? "gpu" : "-" });
        try { Process.Start(new ProcessStartInfo(Application.ExecutablePath, arg) { Verb = "runas", UseShellExecute = true }); FindForm().Close(); } catch (System.ComponentModel.Win32Exception) { Kabar(T("Dibatalkan: tanpa hak administrator, kartu tidak bisa ditulis.", "Cancelled: the card cannot be written without administrator rights."), Rupa.MERAH); }
    }
    static string B64(string s) { return s.Length == 0 ? "-" : Convert.ToBase64String(Encoding.UTF8.GetBytes(s)); } static string Buka64(string s) { return s == "-" ? "" : Encoding.UTF8.GetString(Convert.FromBase64String(s)); }
    public void Teruskan(string[] a) { KartuSd k = new KartuSd { Nomor = int.Parse(a[2]), Ukuran = long.Parse(a[3]), Nama = Buka64(a[4]) }; string e = Buka64(a[5]); nama.Text = Buka64(a[6]); folder = Buka64(a[7]); if (e.Length > 0) esd = e; gpu.Checked = a[9] == "gpu"; IsiSumber(); Jalan(k, a[1] == "baru", e.Length > 0 ? e : null, nama.Text, folder, gpu.Checked); }

    [DllImport("kernel32")] static extern uint SetThreadExecutionState(uint f);
    async void Jalan(KartuSd k, bool baru, string e, string n, string f, bool g)
    {
        if (sibuk) return; sibuk = true; SaatSibuk(true); foreach (Control c in new Control[] { kartu, sumber, nama, segar, ubah, buat, driver }) c.Enabled = false; gpu.Enabled = false; batal.Visible = true; maju.Visible = true; lanjut.Text = baru ? T("Seluruhnya bisa 40 menit sampai 1,5 jam, tergantung kecepatan kartu. PC boleh dipakai, tapi jangan cabut kartunya.", "The whole process can take 40 minutes to 1.5 hours, depending on the card's speed. You can keep using the PC, but do not remove the card.") : ""; Kabar(T("Menyiapkan…", "Preparing…"), Rupa.ABU);
        Exception gagal = null; SetThreadExecutionState(0x80000001);      /* PC jangan tidur di tengah jalan */
        try
        {
            await Task.Run(() => { mesin = new PembuatKartu(f); mesin.Lapor = (t, p) => { try { BeginInvoke((Action)(() => { if (!sibuk || mesin.Batalkan) return; Kabar(t, Rupa.ABU); if (p < 0) maju.Style = ProgressBarStyle.Marquee; else { maju.Style = ProgressBarStyle.Continuous; maju.Value = Math.Max(0, Math.Min(1000, (int)(p * 1000))); } })); } catch (InvalidOperationException) { } }; KartuSd s = KartuSd.Cari(false).FirstOrDefault(x => x.Nomor == k.Nomor && x.Ukuran == k.Ukuran && x.Nama == k.Nama); if (s == null) throw new Salah(T("Kartu yang dipilih sudah tidak terpasang. Pilih lagi.", "The selected card is no longer connected. Select it again.")); if (baru) mesin.Buat(s, e, n, g); else mesin.PerbaruiDriver(s, g); });
        }
        catch (Exception x) { gagal = x; }
        SetThreadExecutionState(0x80000000); sibuk = false; SaatSibuk(false); foreach (Control c in new Control[] { kartu, sumber, nama, segar, ubah, buat, driver }) c.Enabled = true; gpu.Enabled = true; batal.Visible = false; maju.Visible = false;
        if (gagal is Dibatalkan || (gagal != null && mesin != null && mesin.Batalkan)) { Kabar(T("Dihentikan.", "Stopped."), Rupa.MERAH); lanjut.Text = ""; } else if (gagal != null) { Kabar(Kerja.Pesan(gagal), Rupa.MERAH); lanjut.Text = mesin == null ? "" : T("Catatan lengkap: ", "Full log: ") + mesin.Catatan; }
        else { Kabar(baru ? T("Selesai. Isi kartu sudah dibaca ulang dan cocok.", "Done. The card was read back and matches.") : T("Selesai. Driver sudah ada di kartu.", "Done. The drivers are on the card."), Rupa.HIJAU); lanjut.Text = baru ? T("Langkah berikutnya:\r\n1. Pindahkan kartu SD ke HP.\r\n2. Buka tab boot.img di aplikasi ini, buat boot.img dual boot, lalu pasang ke HP.\r\n3. Pilih Windows di menu saat HP menyala. Penyiapan pertama butuh 15 sampai 30 menit dan HP restart sendiri, jadi pilih Windows lagi kalau menunya muncul.", "Next steps:\r\n1. Move the SD card to the phone.\r\n2. Open the boot.img tab in this app, create a dual boot boot.img and flash it to the phone.\r\n3. Choose Windows in the menu when the phone starts. The first setup takes 15 to 30 minutes and restarts the phone by itself, so choose Windows again if the menu appears.") : T("Kembalikan kartu ke HP lalu nyalakan Windows. Drivernya dipasang sendiri dalam beberapa menit pertama. Pakai juga boot.img yang dibuat dengan versi aplikasi ini.", "Put the card back in the phone and start Windows. The drivers install themselves within the first few minutes. Use a boot.img made with this version of the app as well."); if (g) lanjut.Text += baru ? T("\r\n4. GPU belum tampil sampai Windows restart sendiri sekali, sesudah masuk desktop dan drivernya terpasang.", "\r\n4. The GPU does not show up until Windows has restarted itself once, after you reach the desktop and the driver is installed.") : T(" GPU belum tampil sampai Windows restart sendiri sekali, sekitar tiga menit sesudah menyala.", " The GPU does not show up until Windows has restarted itself once, about three minutes after it starts."); }
        IsiSumber(); CariKartu();
    }
}

/* ================= tab 2: boot.img ================= */
sealed class TabBoot : TabPage
{
    readonly Button pilih = Rupa.Tombol(B.T("Pilih boot.img atau zip ROM…", "Choose boot.img or ROM zip…")), buat = Rupa.Tombol(B.T("Buat boot.img dual boot", "Create dual boot boot.img")), salin = Rupa.Tombol(B.T("Salin perintah", "Copy commands")), folder = Rupa.Tombol(B.T("Buka folder", "Open folder"));
    readonly Label[] nilai = new Label[4]; readonly Label kabar = Rupa.Redup("", 10), cara = Rupa.Redup("", 6); readonly TextBox perintah = new TextBox { ReadOnly = true, Multiline = true, Font = new Font("Consolas", 9.75f), BackColor = Color.FromArgb(245, 245, 245), BorderStyle = BorderStyle.FixedSingle, Dock = DockStyle.Top, Height = 42, Margin = new Padding(0, 0, 0, 10) }; readonly ProgressBar maju = Rupa.Maju(); readonly FlowLayoutPanel bawah = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0) };
    Citra citra; string asal, hasil; bool sibuk; static string T(string id, string en) { return B.T(id, en); }
    public bool Sibuk { get { return sibuk; } }

    public TabBoot()
    {
        Text = "2. boot.img"; FlowLayoutPanel atas = new FlowLayoutPanel { AutoSize = true, WrapContents = false, Margin = new Padding(0, 0, 0, 14) }; Label seret = Rupa.Tulisan(T("atau seret berkasnya ke jendela ini", "or drag the file onto this window")); seret.ForeColor = Rupa.ABU; seret.Anchor = AnchorStyles.Left; atas.Controls.Add(pilih); atas.Controls.Add(seret);
        TableLayoutPanel info = new TableLayoutPanel { AutoSize = true, ColumnCount = 2, RowCount = 4, Margin = new Padding(0, 0, 0, 14), Dock = DockStyle.Top }; info.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 80)); info.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100)); string[] nama = { T("Berkas", "File"), "Kernel", T("HP", "Phone"), "Menu" };
        for (int i = 0; i < 4; i++) { info.RowStyles.Add(new RowStyle(SizeType.Absolute, 28)); Label k = Rupa.Tulisan(nama[i]); k.ForeColor = Rupa.ABU; k.Margin = new Padding(0, 3, 0, 3); nilai[i] = new Label { Text = "-", AutoEllipsis = true, Dock = DockStyle.Fill, Margin = new Padding(0, 3, 0, 3), UseMnemonic = false }; info.Controls.Add(k, 0, i); info.Controls.Add(nilai[i], 1, i); }
        buat.Enabled = false; buat.Margin = new Padding(0, 0, 0, 14); cara.ForeColor = Color.Black; bawah.Controls.Add(salin); bawah.Controls.Add(folder); cara.Visible = perintah.Visible = bawah.Visible = false;
        Controls.Add(Rupa.Susun(Rupa.Judul(T("Tambahkan menu Android / Windows ke boot.img", "Add an Android / Windows menu to boot.img")), Rupa.Redup(T("Pilih boot.img dari ROM yang terpasang di Redmi S2. Berkas aslinya tidak diubah, hasilnya jadi berkas baru. Ulangi setiap kali ganti ROM atau kernel. Menu ini hanya pembukanya: Windows ada di kartu SD yang dibuat di tab 1.", "Choose the boot.img of the ROM installed on the Redmi S2. The original is not changed, the result is a new file. Repeat this whenever you change the ROM or kernel. The menu only opens Windows: Windows itself lives on the SD card made in tab 1."), 14), atas, info, buat, maju, kabar, cara, perintah, bawah));
        pilih.Click += delegate { using (OpenFileDialog d = new OpenFileDialog { Filter = T("boot.img atau zip ROM", "boot.img or ROM zip") + "|*.img;*.zip;*.win|" + T("Semua berkas", "All files") + "|*.*" }) if (d.ShowDialog(FindForm()) == DialogResult.OK) Buka(d.FileName); }; buat.Click += delegate { Mulai(); };
        salin.Click += delegate { try { Clipboard.SetText(perintah.Text); salin.Text = T("Tersalin", "Copied"); } catch (Exception) { perintah.Focus(); perintah.SelectAll(); } }; folder.Click += delegate { Process.Start("explorer.exe", "/select,\"" + hasil + "\""); };
    }
    void AturSibuk(bool s) { sibuk = s; pilih.Enabled = !s; buat.Enabled = !s && citra != null; maju.Visible = s; UseWaitCursor = s; }
    void Kabar(string t, Color w) { kabar.Text = t; kabar.ForeColor = w; }
    public async void Buka(string jalur)
    {
        if (sibuk) return; citra = null; asal = jalur; cara.Visible = perintah.Visible = bawah.Visible = false; foreach (Label l in nilai) l.Text = "-"; nilai[0].Text = Path.GetFileName(jalur); Kabar(T("Membaca berkas…", "Reading the file…"), Rupa.ABU); AturSibuk(true);
        try { string nama = null; Citra c = await Task.Run(() => { Isi.Muat(); return new Citra(Kerja.Baca(jalur, out nama)); }); citra = c; nilai[0].Text = nama; nilai[1].Text = "Linux " + c.Linux; nilai[2].Text = c.Hp.Cocok.Contains("xiaomi,ysl") ? "Redmi S2 (ysl)" : T("Cocok dengan Redmi S2 (ysl)", "Matches the Redmi S2 (ysl)"); nilai[3].Text = c.SudahAda ? T("Sudah ada, akan diganti dengan versi aplikasi ini", "Already present, will be replaced with this app's version") : T("Belum ada", "Not present yet"); Kabar(T("Siap. Klik \"Buat boot.img dual boot\".", "Ready. Click \"Create dual boot boot.img\"."), Rupa.ABU); }
        catch (Exception e) { Kabar(Kerja.Pesan(e), Rupa.MERAH); }
        AturSibuk(false); if (citra != null) buat.Focus();
    }
    async void Mulai()
    {
        if (sibuk || citra == null) return; string tujuan; Citra c = citra; string a = asal;
        using (SaveFileDialog d = new SaveFileDialog { Title = T("Simpan boot.img dual boot", "Save the dual boot boot.img"), Filter = "boot.img|*.img", FileName = Kerja.NamaHasil(a), InitialDirectory = Path.GetDirectoryName(Path.GetFullPath(a)) }) { if (d.ShowDialog(FindForm()) != DialogResult.OK) return; tujuan = d.FileName; }
        cara.Visible = perintah.Visible = bawah.Visible = false; salin.Text = T("Salin perintah", "Copy commands"); Kabar(T("Menyisipkan menu, lalu membaca ulang hasilnya…", "Adding the menu, then reading the result back…"), Rupa.ABU); AturSibuk(true); bool jadi = false;
        try { await Task.Run(() => Kerja.Buat(c, a, tujuan)); jadi = true; } catch (Exception e) { Kabar(Kerja.Pesan(e), Rupa.MERAH); }
        AturSibuk(false); if (!jadi) return; hasil = tujuan; Kabar(string.Format(T("Selesai. {0} sudah dibaca ulang dan isinya cocok.", "Done. {0} was read back and matches."), Path.GetFileName(tujuan)), Rupa.HIJAU);
        cara.Text = T("Kartu SD Windows dari tab 1 harus sudah jadi dan terpasang di HP. Tanpa kartu itu, pilihan Windows tidak jalan.\r\n\r\nCara memasang: matikan HP, tahan Volume bawah + Power sampai masuk fastboot bawaan (bukan layar lk2nd), sambungkan ke PC, lalu jalankan:", "The Windows SD card from tab 1 must be finished and in the phone. Without it, the Windows choice does not work.\r\n\r\nHow to flash: turn the phone off, hold Volume down + Power until the stock fastboot screen appears (not lk2nd), connect it to the PC, then run:"); perintah.Text = "fastboot flash boot \"" + tujuan + "\"\r\nfastboot reboot"; perintah.Select(0, 0); cara.Visible = perintah.Visible = bawah.Visible = true;
        perintah.Height = (perintah.GetLineFromCharIndex(perintah.TextLength) + 1) * TextRenderer.MeasureText("X", perintah.Font).Height + perintah.Height - perintah.ClientSize.Height + 6; int perlu = Controls[0].GetPreferredSize(new Size(ClientSize.Width, 0)).Height; if (perlu > ClientSize.Height) FindForm().ClientSize = new Size(FindForm().ClientSize.Width, FindForm().ClientSize.Height + perlu - ClientSize.Height); salin.Focus();
    }
}

sealed class Jendela : Form
{
    TabControl tab; TabKartu kartu; TabBoot boot; readonly LinkLabel bahasa = new LinkLabel { AutoSize = true, BackColor = SystemColors.Control }; static string T(string id, string en) { return B.T(id, en); }
    public Jendela(string[] a)
    {
        SuspendLayout(); AutoScaleDimensions = new SizeF(96, 96); AutoScaleMode = AutoScaleMode.Dpi; Font = new Font("Segoe UI", 9.75f); Text = "Windows Redmi S2"; FormBorderStyle = FormBorderStyle.FixedSingle; MaximizeBox = false; StartPosition = FormStartPosition.CenterScreen; ClientSize = new Size(656, 560); AllowDrop = true; Padding = new Padding(6);
        try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }
        Controls.Add(bahasa); Pasang(); ResumeLayout(true); bahasa.Location = new Point(ClientSize.Width - bahasa.PreferredWidth - 10, 9); bahasa.LinkClicked += delegate { if (kartu.Sibuk || boot.Sibuk) return; int i = tab.SelectedIndex; B.Indonesia = !B.Indonesia; Font f = Font; SuspendLayout(); Controls.Remove(tab); tab.Dispose(); Pasang(); tab.Scale(new SizeF(CurrentAutoScaleDimensions.Width / 96f, CurrentAutoScaleDimensions.Height / 96f)); ResumeLayout(true); tab.SelectedIndex = i; bahasa.Location = new Point(ClientSize.Width - bahasa.PreferredWidth - 10, 9); };
        DragEnter += (o, e) => { e.Effect = !kartu.Sibuk && !boot.Sibuk && e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None; }; DragDrop += (o, e) => { string[] f = (string[])e.Data.GetData(DataFormats.FileDrop); if (f != null && f.Length > 0) { Activate(); tab.SelectedIndex = 1; boot.Buka(f[0]); } };
        FormClosing += (o, e) => { if (boot.Sibuk || kartu.Sibuk) { e.Cancel = true; if (kartu.Sibuk) MessageBox.Show(this, T("Kartu sedang dibuat. Klik Batalkan dulu kalau mau berhenti.", "The card is being created. Click Cancel first if you want to stop."), Text); } };
        Shown += delegate { if (a.Length == 10 && a[0] == "--kartu") kartu.Teruskan(a); else if (a.Length > 0 && File.Exists(a[0])) { tab.SelectedIndex = 1; boot.Buka(a[0]); } };
    }
    void Pasang() { tab = new TabControl { Dock = DockStyle.Fill, Padding = new Point(12, 5) }; kartu = new TabKartu(); boot = new TabBoot(); tab.TabPages.Add(kartu); tab.TabPages.Add(boot); Controls.Add(tab); bahasa.Text = B.Indonesia ? "English" : "Bahasa Indonesia"; bahasa.BringToFront(); }
}

static class Program
{
    [STAThread]
    static int Main(string[] a)
    {
        if (a.Length > 0 && a[0] == "--tanpa-jendela")
        {
            /* untuk skrip dan uji:  --tanpa-jendela <boot.img atau zip> [hasil.img]      tanpa hasil = hanya memeriksa
               --tanpa-jendela kartu <nomor disk> <folder kerja> <nama akun> [berkas.esd] [gpu] [maya]      --tanpa-jendela driver <nomor disk> <folder kerja> [gpu] [maya]      --tanpa-jendela daftar */
            StreamWriter w = new StreamWriter(Console.OpenStandardOutput(), new UTF8Encoding(false)) { AutoFlush = true };
            try
            {
                if (a[1] == "tandatangani") { new PembuatKartu(a[3]).TandaTangani(a[2], a.Length > 4 ? a[4] : null); return 0; } if (a[1] == "uraikan") { PembuatKartu.Uraikan(a[2], long.Parse(a[3]), a[4]); return 0; }
                if (a[1] == "daftar") { foreach (KartuSd k in KartuSd.Cari(a.Contains("maya"))) w.WriteLine(k.Nomor + ": " + k + (k.Maya ? " maya" : "") + (k.Terkunci ? " terkunci" : "")); return 0; }
                if (a[1] == "kartu" || a[1] == "driver")
                {
                    bool maya = a.Contains("maya"), g = a.Contains("gpu"); KartuSd k = KartuSd.Cari(maya).FirstOrDefault(x => x.Nomor == int.Parse(a[2])); if (k == null) throw new Salah("disk " + a[2] + " bukan kartu SD"); PembuatKartu m = new PembuatKartu(a[3]); string dulu = ""; m.Lapor = (t, p) => { string s = t + (p >= 0 ? " " + (int)(p * 20) * 5 + "%" : ""); string q = System.Text.RegularExpressions.Regex.Replace(s, @"\([^)]*\)", ""); if (q != dulu) w.WriteLine(DateTime.Now.ToString("HH:mm:ss ") + s); dulu = q; };
                    if (a[1] == "kartu") m.Buat(k, a.Length > 5 && a[5] != "maya" && a[5] != "gpu" ? a[5] : null, a[4], g); else m.PerbaruiDriver(k, g); w.WriteLine("SELESAI"); return 0;
                }
                string nama; Isi.Muat(); Citra c = new Citra(Kerja.Baca(a[1], out nama)); w.WriteLine("Berkas: " + nama); w.WriteLine("Kernel: Linux " + c.Linux); w.WriteLine("HP: " + c.Hp.Model + " | " + c.Hp.Cocok); w.WriteLine("Menu: " + (c.SudahAda ? "sudah ada" : "belum ada")); if (a.Length > 2) { Kerja.Buat(c, a[1], a[2]); w.WriteLine("Hasil: " + a[2]); } return 0;
            }
            catch (Exception e) { w.WriteLine("GAGAL: " + Kerja.Pesan(e)); return 1; }
        }
        if (a.Length == 10 && a[0] == "--kartu") B.Indonesia = a[8] == "id"; Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false); Application.Run(new Jendela(a)); return 0;
    }
}
