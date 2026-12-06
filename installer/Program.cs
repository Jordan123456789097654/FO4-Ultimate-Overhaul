using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Net.Http;
using System.Text.Json;
using System.Threading.Tasks;
using System.Windows.Forms;
using Microsoft.Win32;

namespace FO4UltimateOverhaul.Installer
{
    public class OverhaulConfig
    {
        public string menuKey { get; set; } = "F5";
        public bool pauseOnMenu { get; set; } = true;
        public bool showViewerDiscretion { get; set; } = true;
        public string gorePreset { get; set; } = "Extreme";
        public bool boostDismemberment { get; set; } = true;
        public bool extraBloodSplatter { get; set; } = true;
        public bool bloodyMessExplosions { get; set; } = true;
        public bool npcBleedOut { get; set; } = true;
        public string aiDifficulty { get; set; } = "Aggressive";
        public double headshotMultiplier { get; set; } = 2.0;
        public int maxSquadSize { get; set; } = 10;
        public bool squadEssential { get; set; } = true;
        public string syndicateName { get; set; } = "Commonwealth Syndicate";
        public string syndicateStyle { get; set; } = "Raiders";
        public bool autoDepositTribute { get; set; } = true;
        public bool randomFactionRaids { get; set; } = true;
        public bool rivalsRecaptureSettlements { get; set; } = true;
        public bool unlimitedSettlementBudget { get; set; } = true;
        public bool zeroFusionCoreDrain { get; set; } = true;
        public double economyMultiplier { get; set; } = 2.5;
        public bool enableGoreModule { get; set; } = true;
        public bool enableSquadModule { get; set; } = true;
        public bool enableSyndicateModule { get; set; } = true;
        public bool enableSettlementModule { get; set; } = true;
        public bool enableCheatsModule { get; set; } = true;
    }

    internal static class Program
    {
        public const string BundledVersion = "1.1.0";
        private const string VersionJsonUrl = "https://raw.githubusercontent.com/Jordan123456789097654/FO4-Ultimate-Overhaul/main/version.json";
        public const string PluginDownloadUrl = "https://github.com/Jordan123456789097654/FO4-Ultimate-Overhaul/releases/latest/download/FO4UltimateOverhaul.dll";

        [STAThread]
        private static void Main(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);

            if (args.Length >= 2 && args[0] == "--launch")
            {
                RunQuickLaunch(args[1]);
                return;
            }

            Application.Run(new MainForm());
        }

        private static void RunQuickLaunch(string gameDir)
        {
            try
            {
                string f4se = Path.Combine(gameDir, "f4se_loader.exe");
                if (File.Exists(f4se))
                {
                    Process.Start(new ProcessStartInfo
                    {
                        FileName = f4se,
                        WorkingDirectory = gameDir,
                        UseShellExecute = true
                    });
                    return;
                }
            }
            catch { }

            Application.Run(new MainForm());
        }

        public static string DetectFallout4Dir()
        {
            string[] candidates =
            {
                @"C:\Program Files (x86)\Steam\steamapps\common\Fallout 4",
                @"C:\Program Files\Steam\steamapps\common\Fallout 4",
                @"D:\SteamLibrary\steamapps\common\Fallout 4",
                @"E:\SteamLibrary\steamapps\common\Fallout 4"
            };

            foreach (string c in candidates)
            {
                if (File.Exists(Path.Combine(c, "Fallout4.exe")))
                    return c;
            }

            try
            {
                using var key = Registry.LocalMachine.OpenSubKey(@"SOFTWARE\WOW6432Node\Bethesda Softworks\Fallout4")
                             ?? Registry.LocalMachine.OpenSubKey(@"SOFTWARE\Bethesda Softworks\Fallout4");
                string val = key?.GetValue("Installed Path") as string;
                if (!string.IsNullOrEmpty(val) && File.Exists(Path.Combine(val, "Fallout4.exe")))
                    return val;
            }
            catch { }

            return "";
        }

        public static (string fo4Version, bool hasF4se, string f4seDll) InspectGameDir(string dir)
        {
            if (string.IsNullOrWhiteSpace(dir) || !File.Exists(Path.Combine(dir, "Fallout4.exe")))
                return ("Not Found", false, "");

            string ver = "Unknown";
            try
            {
                ver = FileVersionInfo.GetVersionInfo(Path.Combine(dir, "Fallout4.exe")).FileVersion ?? "Unknown";
            }
            catch { }

            bool hasLoader = File.Exists(Path.Combine(dir, "f4se_loader.exe"));
            string dllName = "";
            try
            {
                var dlls = Directory.GetFiles(dir, "f4se_*.dll");
                if (dlls.Length > 0) dllName = Path.GetFileName(dlls[0]);
            }
            catch { }

            return (ver, hasLoader && !string.IsNullOrEmpty(dllName), dllName);
        }
    }

    public class MainForm : Form
    {
        private readonly Color _bg = Color.FromArgb(18, 22, 28);
        private readonly Color _card = Color.FromArgb(28, 34, 44);
        private readonly Color _border = Color.FromArgb(48, 58, 74);
        private readonly Color _text = Color.FromArgb(236, 242, 248);
        private readonly Color _muted = Color.FromArgb(150, 165, 185);
        private readonly Color _accentGreen = Color.FromArgb(46, 204, 113);
        private readonly Color _accentBlue = Color.FromArgb(56, 189, 248);
        private readonly Color _accentAmber = Color.FromArgb(245, 158, 11);
        private readonly Color _accentRed = Color.FromArgb(239, 68, 68);

        private TextBox _txtGameDir;
        private Label _lblStatusPill;
        private ProgressBar _progress;
        private Label _lblProgress;
        private RichTextBox _logBox;

        // Module & Settings controls
        private CheckBox _chkGore, _chkSquad, _chkSyndicate, _chkSettlement, _chkCheats;
        private CheckBox _chkViewerDiscretion, _chkUnlimitedBudget, _chkZeroFusion, _chkPauseMenu, _chkShortcut;
        private ComboBox _cmbGorePreset, _cmbAiDiff, _cmbSyndicateStyle;
        private NumericUpDown _numEconMult;
        private TextBox _txtSyndicateName;

        private Button _btnInstall, _btnRepair, _btnUninstall, _btnLaunch;

        public MainForm()
        {
            Text = "FO4 Ultimate Overhaul â€” Installer & Launcher v" + Program.BundledVersion;
            Size = new Size(780, 780);
            MinimumSize = new Size(760, 770);
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = _bg;
            ForeColor = _text;
            Font = new Font("Segoe UI", 9.5f);

            BuildUI();

            string detected = Program.DetectFallout4Dir();
            if (!string.IsNullOrEmpty(detected))
            {
                _txtGameDir.Text = detected;
                LoadExistingConfig(detected);
            }
            RefreshGameStatus();
        }

        private void BuildUI()
        {
            // Header
            var header = new Panel { Dock = DockStyle.Top, Height = 72, BackColor = Color.FromArgb(22, 27, 35), Padding = new Padding(20, 14, 20, 10) };
            var lblTitle = new Label
            {
                Text = "FO4 ULTIMATE OVERHAUL",
                Font = new Font("Segoe UI", 16f, FontStyle.Bold),
                ForeColor = _accentBlue,
                AutoSize = true,
                Location = new Point(20, 12)
            };
            var lblSub = new Label
            {
                Text = "All-in-One F5 Hub â€¢ Extreme Gore â€¢ Squads â€¢ Syndicate â€¢ Settlements â€¢ Power Armor",
                Font = new Font("Segoe UI", 9f),
                ForeColor = _muted,
                AutoSize = true,
                Location = new Point(22, 42)
            };
            header.Controls.Add(lblTitle);
            header.Controls.Add(lblSub);
            Controls.Add(header);

            // Game Folder Card
            var cardPath = CreateCard(20, 84, 724, 86);
            cardPath.Controls.Add(new Label { Text = "Fallout 4 Installation", Font = new Font("Segoe UI", 9.5f, FontStyle.Bold), Location = new Point(14, 10), AutoSize = true });
            _lblStatusPill = new Label { Text = "Checking...", ForeColor = _accentAmber, Location = new Point(200, 11), AutoSize = true, Font = new Font("Segoe UI", 9f, FontStyle.Bold) };
            cardPath.Controls.Add(_lblStatusPill);

            _txtGameDir = new TextBox { Location = new Point(14, 38), Width = 600, BackColor = _bg, ForeColor = _text, BorderStyle = BorderStyle.FixedSingle };
            _txtGameDir.TextChanged += (_, _) => RefreshGameStatus();
            var btnBrowse = CreateButton("Browse...", 624, 36, 84, 28, _border);
            btnBrowse.Click += (_, _) => BrowseGameDir();
            cardPath.Controls.Add(_txtGameDir);
            cardPath.Controls.Add(btnBrowse);
            Controls.Add(cardPath);

            // Modules & Pre-Launch Config Card
            var cardCfg = CreateCard(20, 182, 724, 240);
            cardCfg.Controls.Add(new Label { Text = "Modules & Pre-Launch Settings (saved to FO4UltimateOverhaul.json)", Font = new Font("Segoe UI", 9.5f, FontStyle.Bold), Location = new Point(14, 10), AutoSize = true });

            _chkGore = CreateCheck("Gore & Combat Overhaul", 16, 38, true);
            _chkSquad = CreateCheck("Squad & Companion Commander", 16, 64, true);
            _chkSyndicate = CreateCheck("Wasteland Syndicate Empire", 16, 90, true);
            _chkSettlement = CreateCheck("Settlements & Economy Overhaul", 16, 116, true);
            _chkCheats = CreateCheck("F5 Cheats, Items & Power Armor", 16, 142, true);

            _chkViewerDiscretion = CreateCheck("Show Viewer Discretion Warning", 16, 174, true);
            _chkUnlimitedBudget = CreateCheck("Unlimited Settlement Budget", 16, 200, true);

            cardCfg.Controls.AddRange(new Control[] { _chkGore, _chkSquad, _chkSyndicate, _chkSettlement, _chkCheats, _chkViewerDiscretion, _chkUnlimitedBudget });

            // Right column settings
            int rx = 360;
            cardCfg.Controls.Add(new Label { Text = "Gore Preset:", Location = new Point(rx, 40), AutoSize = true, ForeColor = _muted });
            _cmbGorePreset = CreateCombo(rx + 125, 37, 190, new[] { "Extreme", "Brutal", "Vanilla" }, 0);

            cardCfg.Controls.Add(new Label { Text = "AI Difficulty:", Location = new Point(rx, 70), AutoSize = true, ForeColor = _muted });
            _cmbAiDiff = CreateCombo(rx + 125, 67, 190, new[] { "Aggressive", "Hardcore", "Vanilla" }, 0);

            cardCfg.Controls.Add(new Label { Text = "Economy Mult:", Location = new Point(rx, 100), AutoSize = true, ForeColor = _muted });
            _numEconMult = new NumericUpDown
            {
                Location = new Point(rx + 125, 97),
                Width = 90,
                DecimalPlaces = 1,
                Increment = 0.5m,
                Minimum = 1.0m,
                Maximum = 10.0m,
                Value = 2.5m,
                BackColor = _bg,
                ForeColor = _text
            };

            cardCfg.Controls.Add(new Label { Text = "Syndicate Name:", Location = new Point(rx, 130), AutoSize = true, ForeColor = _muted });
            _txtSyndicateName = new TextBox { Location = new Point(rx + 125, 127), Width = 190, Text = "Commonwealth Syndicate", BackColor = _bg, ForeColor = _text, BorderStyle = BorderStyle.FixedSingle };

            cardCfg.Controls.Add(new Label { Text = "Syndicate Style:", Location = new Point(rx, 160), AutoSize = true, ForeColor = _muted });
            _cmbSyndicateStyle = CreateCombo(rx + 125, 157, 190, new[] { "Raiders", "Gunners", "Minutemen" }, 0);

            _chkZeroFusion = CreateCheck("0 Fusion Core Drain", rx, 190, true);
            _chkPauseMenu = CreateCheck("Pause Game on F5", rx + 175, 190, true);
            _chkShortcut = CreateCheck("Create Desktop Shortcut", rx, 214, true);

            cardCfg.Controls.AddRange(new Control[] {
                _cmbGorePreset, _cmbAiDiff, _numEconMult, _txtSyndicateName, _cmbSyndicateStyle,
                _chkZeroFusion, _chkPauseMenu, _chkShortcut
            });
            Controls.Add(cardCfg);

            // Presets & Tools card
            var cardTools = CreateCard(20, 434, 724, 92);
            cardTools.Controls.Add(new Label { Text = "Presets & Tools", Font = new Font("Segoe UI", 9.5f, FontStyle.Bold), Location = new Point(14, 8), AutoSize = true });
            cardTools.Controls.Add(new Label { Text = "Preset:", Location = new Point(14, 38), AutoSize = true, ForeColor = _muted });
            _cmbPreset = CreateCombo(70, 35, 200, new[] { "Custom", "Vanilla+ (light gore)", "Brutal (balanced)", "Extreme (max gore + hardcore AI)", "Sandbox (all cheats + unlimited)" }, 0);
            _cmbPreset.SelectedIndexChanged += (_, _) => ApplyPreset(_cmbPreset.SelectedIndex);
            var btnUpdate = CreateButton("Check Updates", 284, 32, 120, 28, _border);
            btnUpdate.Click += async (_, _) => await CheckForUpdatesAsync();
            var btnBackup = CreateButton("Backup Config", 410, 32, 120, 28, _border);
            btnBackup.Click += (_, _) => BackupConfig();
            var btnRestore = CreateButton("Restore Backup", 536, 32, 120, 28, _border);
            btnRestore.Click += (_, _) => RestoreConfig();
            var btnOpenGame = CreateButton("Open Game Folder", 14, 62, 150, 24, _border);
            btnOpenGame.Click += (_, _) => OpenFolder(_txtGameDir.Text.Trim());
            var btnOpenCfg = CreateButton("Open Config Folder", 170, 62, 150, 24, _border);
            btnOpenCfg.Click += (_, _) => OpenFolder(Path.Combine(_txtGameDir.Text.Trim(), "Data", "F4SE", "Plugins"));
            var btnF4se = CreateButton("Get F4SE", 326, 62, 100, 24, _border);
            btnF4se.Click += (_, _) => Process.Start(new ProcessStartInfo("https://f4se.silverlock.org/") { UseShellExecute = true });
            var btnRepo = CreateButton("GitHub Repo", 432, 62, 110, 24, _border);
            btnRepo.Click += (_, _) => Process.Start(new ProcessStartInfo("https://github.com/Jordan123456789097654/FO4-Ultimate-Overhaul") { UseShellExecute = true });
            var btnReset = CreateButton("Reset Defaults", 548, 62, 108, 24, _border);
            btnReset.Click += (_, _) => ApplyPreset(3);
            cardTools.Controls.AddRange(new Control[] { _cmbPreset, btnUpdate, btnBackup, btnRestore, btnOpenGame, btnOpenCfg, btnF4se, btnRepo, btnReset });
            Controls.Add(cardTools);

            // Action Buttons + Progress
            _btnInstall = CreateButton("Install / Update Mod", 20, 538, 190, 40, _accentGreen);
            _btnInstall.ForeColor = Color.FromArgb(12, 18, 14);
            _btnInstall.Click += async (_, _) => await InstallOrUpdateAsync(false);

            _btnRepair = CreateButton("Repair Config", 220, 538, 140, 40, _border);
            _btnRepair.Click += async (_, _) => await InstallOrUpdateAsync(true);

            _btnUninstall = CreateButton("Uninstall", 370, 538, 130, 40, _accentRed);
            _btnUninstall.Click += (_, _) => UninstallMod();

            _btnLaunch = CreateButton("Launch Fallout 4 (F4SE)", 514, 538, 230, 40, _accentBlue);
            _btnLaunch.ForeColor = Color.FromArgb(10, 18, 24);
            _btnLaunch.Click += (_, _) => LaunchGame();

            Controls.AddRange(new Control[] { _btnInstall, _btnRepair, _btnUninstall, _btnLaunch });

            _progress = new ProgressBar { Location = new Point(20, 588), Width = 724, Height = 12, Style = ProgressBarStyle.Continuous };
            _lblProgress = new Label { Text = "Ready.", Location = new Point(20, 604), AutoSize = true, ForeColor = _muted };
            Controls.Add(_progress);
            Controls.Add(_lblProgress);

            _logBox = new RichTextBox
            {
                Location = new Point(20, 628),
                Size = new Size(724, 100),
                BackColor = Color.FromArgb(14, 17, 22),
                ForeColor = _muted,
                BorderStyle = BorderStyle.FixedSingle,
                ReadOnly = true,
                Font = new Font("Consolas", 8.5f)
            };
            Controls.Add(_logBox);
        }

        private ComboBox _cmbPreset;

        private void ApplyPreset(int idx)
        {
            switch (idx)
            {
                case 1: // Vanilla+
                    _cmbGorePreset.SelectedItem = "Vanilla"; _cmbAiDiff.SelectedItem = "Vanilla";
                    _numEconMult.Value = 1.0m; _chkViewerDiscretion.Checked = false;
                    _chkUnlimitedBudget.Checked = false; _chkZeroFusion.Checked = false;
                    break;
                case 2: // Brutal
                    _cmbGorePreset.SelectedItem = "Brutal"; _cmbAiDiff.SelectedItem = "Aggressive";
                    _numEconMult.Value = 2.0m; _chkViewerDiscretion.Checked = true;
                    _chkUnlimitedBudget.Checked = false; _chkZeroFusion.Checked = false;
                    break;
                case 3: // Extreme
                    _cmbGorePreset.SelectedItem = "Extreme"; _cmbAiDiff.SelectedItem = "Hardcore";
                    _numEconMult.Value = 2.5m; _chkViewerDiscretion.Checked = true;
                    _chkUnlimitedBudget.Checked = true; _chkZeroFusion.Checked = true;
                    break;
                case 4: // Sandbox
                    _cmbGorePreset.SelectedItem = "Extreme"; _cmbAiDiff.SelectedItem = "Aggressive";
                    _numEconMult.Value = 10.0m; _chkViewerDiscretion.Checked = true;
                    _chkUnlimitedBudget.Checked = true; _chkZeroFusion.Checked = true;
                    _chkGore.Checked = _chkSquad.Checked = _chkSyndicate.Checked = _chkSettlement.Checked = _chkCheats.Checked = true;
                    break;
                default: return;
            }
            Log("Applied preset: " + _cmbPreset.SelectedItem);
        }

        private async Task CheckForUpdatesAsync()
        {
            try
            {
                using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(10) };
                http.DefaultRequestHeaders.UserAgent.ParseAdd("FO4UltimateOverhaul-Installer/" + Program.BundledVersion);
                string json = await http.GetStringAsync("https://raw.githubusercontent.com/Jordan123456789097654/FO4-Ultimate-Overhaul/main/version.json");
                using var doc = JsonDocument.Parse(json);
                string latest = doc.RootElement.GetProperty("version").GetString();
                if (latest != Program.BundledVersion)
                    Log("Update available: v" + latest + " (you have v" + Program.BundledVersion + "). Click Install / Update Mod.");
                else
                    Log("You are up to date (v" + latest + ").");
            }
            catch (Exception ex)
            {
                Log("Update check failed: " + ex.Message);
            }
        }

        private string BackupPath() => Path.Combine(Path.GetDirectoryName(Environment.ProcessPath) ?? ".", "FO4UltimateOverhaul.backup.json");

        private void BackupConfig()
        {
            try
            {
                File.WriteAllText(BackupPath(), JsonSerializer.Serialize(ReadUiConfig(), new JsonSerializerOptions { WriteIndented = true }));
                Log("Backed up settings to " + BackupPath());
            }
            catch (Exception ex) { Log("Backup failed: " + ex.Message); }
        }

        private void RestoreConfig()
        {
            try
            {
                if (!File.Exists(BackupPath())) { Log("No backup found."); return; }
                var cfg = JsonSerializer.Deserialize<OverhaulConfig>(File.ReadAllText(BackupPath()));
                if (cfg == null) return;
                _chkGore.Checked = cfg.enableGoreModule;
                _chkSquad.Checked = cfg.enableSquadModule;
                _chkSyndicate.Checked = cfg.enableSyndicateModule;
                _chkSettlement.Checked = cfg.enableSettlementModule;
                _chkCheats.Checked = cfg.enableCheatsModule;
                _chkViewerDiscretion.Checked = cfg.showViewerDiscretion;
                _chkUnlimitedBudget.Checked = cfg.unlimitedSettlementBudget;
                _chkZeroFusion.Checked = cfg.zeroFusionCoreDrain;
                _chkPauseMenu.Checked = cfg.pauseOnMenu;
                _txtSyndicateName.Text = cfg.syndicateName;
                _numEconMult.Value = Math.Clamp((decimal)cfg.economyMultiplier, 1.0m, 10.0m);
                _cmbGorePreset.SelectedItem = cfg.gorePreset;
                _cmbAiDiff.SelectedItem = cfg.aiDifficulty;
                _cmbSyndicateStyle.SelectedItem = cfg.syndicateStyle;
                Log("Restored settings from backup.");
            }
            catch (Exception ex) { Log("Restore failed: " + ex.Message); }
        }

        private static void OpenFolder(string path)
        {
            try
            {
                if (Directory.Exists(path))
                    Process.Start(new ProcessStartInfo("explorer.exe", "\"" + path + "\"") { UseShellExecute = true });
            }
            catch { }
        }

        private Panel CreateCard(int x, int y, int w, int h) => new Panel
        {
            Location = new Point(x, y),
            Size = new Size(w, h),
            BackColor = _card,
            BorderStyle = BorderStyle.FixedSingle
        };

        private CheckBox CreateCheck(string text, int x, int y, bool check) => new CheckBox
        {
            Text = text,
            Location = new Point(x, y),
            AutoSize = true,
            Checked = check,
            ForeColor = _text
        };

        private ComboBox CreateCombo(int x, int y, int w, string[] items, int idx)
        {
            var c = new ComboBox
            {
                Location = new Point(x, y),
                Width = w,
                DropDownStyle = ComboBoxStyle.DropDownList,
                BackColor = _bg,
                ForeColor = _text
            };
            c.Items.AddRange(items);
            c.SelectedIndex = idx;
            return c;
        }

        private Button CreateButton(string text, int x, int y, int w, int h, Color bg)
        {
            var b = new Button
            {
                Text = text,
                Location = new Point(x, y),
                Size = new Size(w, h),
                BackColor = bg,
                ForeColor = _text,
                FlatStyle = FlatStyle.Flat,
                Font = new Font("Segoe UI", 9.5f, FontStyle.Bold),
                Cursor = Cursors.Hand
            };
            b.FlatAppearance.BorderSize = 0;
            return b;
        }

        private void Log(string msg)
        {
            if (InvokeRequired) { Invoke(() => Log(msg)); return; }
            _logBox.AppendText("[" + DateTime.Now.ToString("HH:mm:ss") + "] " + msg + "\n");
            _logBox.ScrollToCaret();
        }

        private void SetProgress(int pct, string status)
        {
            if (InvokeRequired) { Invoke(() => SetProgress(pct, status)); return; }
            _progress.Value = Math.Clamp(pct, 0, 100);
            _lblProgress.Text = status;
        }

        private void BrowseGameDir()
        {
            using var dlg = new FolderBrowserDialog { Description = "Select your Fallout 4 installation folder" };
            if (dlg.ShowDialog() == DialogResult.OK)
            {
                _txtGameDir.Text = dlg.SelectedPath;
                LoadExistingConfig(dlg.SelectedPath);
            }
        }

        private void RefreshGameStatus()
        {
            var (ver, hasF4se, dll) = Program.InspectGameDir(_txtGameDir.Text.Trim());
            if (ver == "Not Found")
            {
                _lblStatusPill.Text = "Fallout4.exe not found";
                _lblStatusPill.ForeColor = _accentRed;
                _btnLaunch.Enabled = false;
            }
            else if (!hasF4se)
            {
                _lblStatusPill.Text = "FO4 v" + ver + " â€¢ F4SE Missing (install F4SE first)";
                _lblStatusPill.ForeColor = _accentAmber;
                _btnLaunch.Enabled = false;
            }
            else
            {
                _lblStatusPill.Text = "FO4 v" + ver + " â€¢ F4SE Ready (" + dll + ")";
                _lblStatusPill.ForeColor = _accentGreen;
                _btnLaunch.Enabled = true;
            }
        }

        private OverhaulConfig ReadUiConfig() => new OverhaulConfig
        {
            menuKey = "F5",
            pauseOnMenu = _chkPauseMenu.Checked,
            showViewerDiscretion = _chkViewerDiscretion.Checked,
            gorePreset = _cmbGorePreset.SelectedItem?.ToString() ?? "Extreme",
            aiDifficulty = _cmbAiDiff.SelectedItem?.ToString() ?? "Aggressive",
            economyMultiplier = (double)_numEconMult.Value,
            syndicateName = string.IsNullOrWhiteSpace(_txtSyndicateName.Text) ? "Commonwealth Syndicate" : _txtSyndicateName.Text.Trim(),
            syndicateStyle = _cmbSyndicateStyle.SelectedItem?.ToString() ?? "Raiders",
            unlimitedSettlementBudget = _chkUnlimitedBudget.Checked,
            zeroFusionCoreDrain = _chkZeroFusion.Checked,
            enableGoreModule = _chkGore.Checked,
            enableSquadModule = _chkSquad.Checked,
            enableSyndicateModule = _chkSyndicate.Checked,
            enableSettlementModule = _chkSettlement.Checked,
            enableCheatsModule = _chkCheats.Checked
        };

        private void LoadExistingConfig(string gameDir)
        {
            try
            {
                string cfgPath = Path.Combine(gameDir, "Data", "F4SE", "Plugins", "FO4UltimateOverhaul.json");
                if (!File.Exists(cfgPath)) return;
                var cfg = JsonSerializer.Deserialize<OverhaulConfig>(File.ReadAllText(cfgPath));
                if (cfg == null) return;

                _chkGore.Checked = cfg.enableGoreModule;
                _chkSquad.Checked = cfg.enableSquadModule;
                _chkSyndicate.Checked = cfg.enableSyndicateModule;
                _chkSettlement.Checked = cfg.enableSettlementModule;
                _chkCheats.Checked = cfg.enableCheatsModule;
                _chkViewerDiscretion.Checked = cfg.showViewerDiscretion;
                _chkUnlimitedBudget.Checked = cfg.unlimitedSettlementBudget;
                _chkZeroFusion.Checked = cfg.zeroFusionCoreDrain;
                _chkPauseMenu.Checked = cfg.pauseOnMenu;
                _txtSyndicateName.Text = cfg.syndicateName;
                _numEconMult.Value = Math.Clamp((decimal)cfg.economyMultiplier, 1.0m, 10.0m);
                _cmbGorePreset.SelectedItem = cfg.gorePreset;
                _cmbAiDiff.SelectedItem = cfg.aiDifficulty;
                _cmbSyndicateStyle.SelectedItem = cfg.syndicateStyle;
                Log("Loaded existing settings from FO4UltimateOverhaul.json.");
            }
            catch { }
        }

        private async Task InstallOrUpdateAsync(bool configOnly)
        {
            string gameDir = _txtGameDir.Text.Trim();
            if (!File.Exists(Path.Combine(gameDir, "Fallout4.exe")))
            {
                MessageBox.Show("Please select a valid Fallout 4 folder.", "Invalid Path", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }

            _btnInstall.Enabled = false;
            _btnRepair.Enabled = false;
            try
            {
                string pluginsDir = Path.Combine(gameDir, "Data", "F4SE", "Plugins");
                Directory.CreateDirectory(pluginsDir);

                SetProgress(25, "Saving module & overhaul configuration...");
                var cfg = ReadUiConfig();
                string cfgPath = Path.Combine(pluginsDir, "FO4UltimateOverhaul.json");
                File.WriteAllText(cfgPath, JsonSerializer.Serialize(cfg, new JsonSerializerOptions { WriteIndented = true }));
                Log("Saved configuration to " + cfgPath);

                if (!configOnly)
                {
                    SetProgress(55, "Installing FO4UltimateOverhaul.dll...");
                    string targetDll = Path.Combine(pluginsDir, "FO4UltimateOverhaul.dll");
                    string localDll = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "FO4UltimateOverhaul.dll");
                    if (File.Exists(localDll))
                    {
                        File.Copy(localDll, targetDll, true);
                        Log("Installed local FO4UltimateOverhaul.dll.");
                    }
                    else
                    {
                        try
                        {
                            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(20) };
                            http.DefaultRequestHeaders.UserAgent.ParseAdd("FO4UltimateOverhaul-Installer/" + Program.BundledVersion);
                            byte[] bytes = await http.GetByteArrayAsync(Program.PluginDownloadUrl);
                            File.WriteAllBytes(targetDll, bytes);
                            Log("Downloaded latest FO4UltimateOverhaul.dll from GitHub.");
                        }
                        catch (Exception ex)
                        {
                            Log("Plugin DLL not bundled or on GitHub yet (" + ex.Message + "). Config saved.");
                        }
                    }

                    if (_chkShortcut.Checked)
                    {
                        SetProgress(85, "Creating Desktop shortcut...");
                        CreateDesktopShortcut(gameDir);
                    }
                }

                SetProgress(100, "Done! Launch via F4SE and press F5 in-game.");
                Log("Install/Update complete.");
            }
            catch (Exception ex)
            {
                SetProgress(0, "Error: " + ex.Message);
                Log("ERROR: " + ex.Message);
            }
            finally
            {
                _btnInstall.Enabled = true;
                _btnRepair.Enabled = true;
            }
        }

        private void UninstallMod()
        {
            string gameDir = _txtGameDir.Text.Trim();
            if (string.IsNullOrWhiteSpace(gameDir)) return;
            try
            {
                string pluginsDir = Path.Combine(gameDir, "Data", "F4SE", "Plugins");
                foreach (string f in new[] { "FO4UltimateOverhaul.dll", "FO4UltimateOverhaul.json", "FO4UltimateOverhaul_save.json" })
                {
                    string p = Path.Combine(pluginsDir, f);
                    if (File.Exists(p)) File.Delete(p);
                }
                string desktop = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
                string lnk = Path.Combine(desktop, "Play Fallout 4 (Ultimate Overhaul).lnk");
                if (File.Exists(lnk)) File.Delete(lnk);

                SetProgress(100, "Uninstalled FO4 Ultimate Overhaul.");
                Log("Removed plugin files, config, and Desktop shortcut.");
            }
            catch (Exception ex)
            {
                Log("Uninstall error: " + ex.Message);
            }
        }

        private void CreateDesktopShortcut(string gameDir)
        {
            try
            {
                string desktop = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
                string lnkPath = Path.Combine(desktop, "Play Fallout 4 (Ultimate Overhaul).lnk");
                string launcherExe = Process.GetCurrentProcess().MainModule?.FileName ?? "";
                Type shellType = Type.GetTypeFromProgID("WScript.Shell");
                if (shellType == null || !File.Exists(launcherExe)) return;

                dynamic shell = Activator.CreateInstance(shellType);
                dynamic sc = shell.CreateShortcut(lnkPath);
                sc.TargetPath = launcherExe;
                sc.Arguments = "--launch \"" + gameDir + "\"";
                sc.WorkingDirectory = Path.GetDirectoryName(launcherExe);
                sc.IconLocation = Path.Combine(gameDir, "Fallout4.exe") + ",0";
                sc.Description = "Launch Fallout 4 with F4SE & FO4 Ultimate Overhaul (F5)";
                sc.Save();
                Log("Created Desktop shortcut.");
            }
            catch (Exception ex)
            {
                Log("Shortcut warning: " + ex.Message);
            }
        }

        private void LaunchGame()
        {
            string gameDir = _txtGameDir.Text.Trim();
            string f4se = Path.Combine(gameDir, "f4se_loader.exe");
            if (!File.Exists(f4se))
            {
                MessageBox.Show("f4se_loader.exe not found in Fallout 4 directory.", "F4SE Required", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            Process.Start(new ProcessStartInfo
            {
                FileName = f4se,
                WorkingDirectory = gameDir,
                UseShellExecute = true
            });
            Log("Launched f4se_loader.exe.");
        }
    }
}

