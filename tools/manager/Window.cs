// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace AdultEnterprise.Setup
{
    internal sealed class Window : Form
    {
        static readonly Color Ink = Color.FromArgb(24, 42, 49);
        static readonly Color Muted = Color.FromArgb(79, 99, 105);
        static readonly Color Teal = Color.FromArgb(0, 101, 90);
        static readonly Color Alert = Color.FromArgb(159, 65, 26);
        static readonly Color Tint = Color.FromArgb(226, 244, 239);
        static readonly Color Paper = Color.FromArgb(246, 248, 248);
        static readonly Color Inactive = Color.FromArgb(222, 229, 229);
        static readonly float Density = SystemDensity();
        const string Install = "Install";
        const string FolderLabel = "LARP folder";
        const string Edition = "PLAYER EDITION";

        readonly TextBox path, hash;
        readonly Label state, detail, note, caption;
        readonly CheckBox confirm, copy;
        readonly Button choose, inspect, primary, restore;
        readonly Panel bar;
        readonly ProgressBar progress;
        string phase, reference, blocker, confirmation, destination;
        bool migration, manual;
        bool working;

        [DllImport("kernel32.dll")]
        static extern bool FreeConsole();

        internal static void Start()
        {
            FreeConsole();
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            using (var form = new Window()) Application.Run(form);
        }

        static float SystemDensity()
        {
            using (var graphics = Graphics.FromHwnd(IntPtr.Zero)) return graphics.DpiX / 96f;
        }

        static int Px(int units) { return (int)Math.Round(units * Density); }

        static T Place<T>(Control owner, T item, int x, int y, int w, int h) where T : Control
        {
            item.SetBounds(Px(x), Px(y), Px(w), Px(h));
            owner.Controls.Add(item);
            return item;
        }

        static Label Title(Control owner, string text, int x, int y, int w, int h,
                           float size, Color color, bool bold = false)
        {
            return Place(owner, new Label { Text = text, ForeColor = color,
                Font = new Font("Segoe UI", size, bold ? FontStyle.Bold : FontStyle.Regular),
                TextAlign = ContentAlignment.MiddleLeft, UseMnemonic = false }, x, y, w, h);
        }

        static Button ActionButton(Control owner, string label, int x, int y, int width, bool main = false)
        {
            var button = Place(owner, new Button { Text = label, FlatStyle = FlatStyle.Flat,
                Font = new Font("Segoe UI Semibold", 10), Cursor = Cursors.Hand,
                BackColor = main ? Teal : Color.White, ForeColor = main ? Color.White : Ink }, x, y, width, 39);
            button.FlatAppearance.BorderColor = main ? Teal : Color.FromArgb(188, 201, 202);
            button.FlatAppearance.MouseOverBackColor = main ? Color.FromArgb(0, 80, 72) : Tint;
            return button;
        }

        internal Window()
        {
            SuspendLayout();
            Text = "Adult Enterprise  ·  Setup";
            // Scale the fixed layout once, including nested card controls.
            AutoScaleMode = AutoScaleMode.None;
            BackColor = Paper;
            ForeColor = Ink;
            Font = new Font("Segoe UI", 10);
            ClientSize = new Size(Px(724), Px(548));
            AutoScroll = true;
            AutoScrollMinSize = ClientSize;
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            ShowIcon = false;

            var top = Place(this, new Panel { BackColor = Ink }, 0, 0, 724, 90);
            var monogram = Title(top, "AE", 28, 21, 48, 48, 16, Ink, true);
            monogram.BackColor = Color.FromArgb(124, 223, 191);
            monogram.TextAlign = ContentAlignment.MiddleCenter;
            Title(top, "Adult Enterprise", 90, 12, 360, 38, 18, Color.White, true);
            Title(top, "Portable setup", 93, 48, 380, 24, 10, Color.FromArgb(196, 217, 218));
            Title(top, Edition, 480, 19, 216, 29, 9, Color.FromArgb(124, 223, 191), true)
                .TextAlign = ContentAlignment.MiddleRight;
            Title(top, Build.Version + "    /    Windows x64", 470, 44, 226, 24, 10, Color.White)
                .TextAlign = ContentAlignment.MiddleRight;

            Title(this, FolderLabel, 25, 106, 663, 26, 11, Ink, true);
            Title(this, "Select the LARP or LMB folder. Close the game and launcher first.",
                  26, 133, 672, 26, 10, Muted);
            var field = Place(this, new Panel { BackColor = Color.White, BorderStyle = BorderStyle.FixedSingle },
                              28, 168, 423, 39);
            path = Place(field, new TextBox { BorderStyle = BorderStyle.None, AccessibleName = FolderLabel,
                Font = new Font("Segoe UI", 10.5f), ForeColor = Ink }, 9, 8, 402, 24);
            choose = ActionButton(this, "Browse…", 461, 168, 105);
            inspect = ActionButton(this, "Check folder", 576, 168, 120);

            var card = Place(this, new Panel { BackColor = Color.White }, 28, 228, 668, 201);
            bar = Place(card, new Panel { BackColor = Teal }, 0, 0, 5, 201);
            state = Title(card, "", 20, 11, 630, 31, 12, Ink, true);
            detail = Title(card, "", 21, 44, 628, 49, 10, Muted);
            detail.TextAlign = ContentAlignment.TopLeft;
            caption = Title(card, "", 21, 96, 625, 25, 9.5f, Muted, true);
            hash = Place(card, new TextBox { ReadOnly = true, BackColor = Color.White,
                ForeColor = Ink, BorderStyle = BorderStyle.None, Font = new Font("Consolas", 10.5f),
                AccessibleName = "Previous module SHA-256" }, 24, 122, 617, 25);
            confirm = Place(card, new CheckBox { Text = "I checked this SHA-256 against a trusted source." },
                            24, 143, 620, 25);
            copy = Place(card, new CheckBox { Text = "Copy my local packs from the previous provider." },
                         24, 170, 620, 25);

            progress = Place(this, new ProgressBar { Style = ProgressBarStyle.Marquee,
                MarqueeAnimationSpeed = 25, Visible = false }, 28, 439, 668, 4);
            note = Title(this, "", 26, 448, 666, 27, 9.5f, Muted);
            restore = ActionButton(this, "Restore", 28, 484, 130);
            primary = ActionButton(this, Install, 484, 484, 212, true);
            var about = ActionButton(this, "Licenses", 169, 484, 110);
            about.Click += (sender, e) => {
                using (var dialog = new Form { Text = "Licenses and source", Width = Px(694), Height = Px(490),
                          StartPosition = FormStartPosition.CenterParent, MinimizeBox = false })
                using (var contents = new TextBox { Dock = DockStyle.Fill, Multiline = true, ReadOnly = true,
                          ScrollBars = ScrollBars.Vertical, WordWrap = true, BackColor = Color.White,
                          Font = new Font("Segoe UI", 10), Text = Program.Notices() })
                {
                    dialog.Controls.Add(contents);
                    contents.Select(0, 0);
                    dialog.ShowDialog(this);
                }
            };

            path.TextChanged += (s, e) => ResetView();
            path.KeyDown += async (s, e) =>
            {
                if (e.KeyCode != Keys.Enter || !inspect.Enabled) return;
                e.SuppressKeyPress = true;
                await Run("inspect");
            };
            choose.Click += async (s, e) =>
            {
                using (var picker = new FolderBrowserDialog {
                    Description = "Select the LARP or LMB folder or its bin folder",
                    ShowNewFolderButton = false })
                {
                    if (picker.ShowDialog(this) != DialogResult.OK) return;
                    path.Text = picker.SelectedPath;
                    await Run("inspect");
                }
            };
            inspect.Click += async (s, e) => await Run("inspect");
            confirm.CheckedChanged += (s, e) => RefreshActions();
            primary.Click += async (s, e) => await Run(phase == "active" || manual ? "verify" : "adopt");
            restore.Click += async (s, e) => await Run("rollback");
            FormClosing += (s, e) => e.Cancel = working;
            ResetView();
            ResumeLayout(true);
        }

        void Status(string title, string description, bool warning = false)
        {
            bar.BackColor = warning ? Alert : Teal;
            state.ForeColor = bar.BackColor;
            state.Text = title;
            detail.Text = description;
        }

        void ResetView()
        {
            phase = reference = blocker = confirmation = destination = null;
            manual = migration = false;
            hash.Text = "";
            hash.Visible = confirm.Visible = copy.Visible = false;
            confirm.Checked = copy.Checked = false;
            note.Text = "Check folder only reads files. Changes need your confirmation.";
            Status("Before you start", "Use VISE 0.9.10. Setup checks the configured plugins folder.\n"
                 + "Older receipts need their original installer.");
            caption.Text = "Restore keeps your preferences and local animation packs.";
            RefreshActions();
        }

        void RefreshActions()
        {
            bool active = phase == "active" || manual;
            choose.Enabled = path.Enabled = !working;
            inspect.Enabled = !working && !String.IsNullOrWhiteSpace(path.Text);
            confirm.Enabled = copy.Enabled = !working;
            primary.Text = active ? "Verify library" : Install;
            primary.Visible = phase == "ready" || active;
            bool canChange = !working && blocker == null && confirmation != null;
            primary.Enabled = !working && (active || (phase == "ready" && canChange &&
                              (reference == null || confirm.Checked)));
            primary.BackColor = primary.Enabled ? Teal : Inactive;
            primary.FlatAppearance.BorderColor = primary.BackColor;
            restore.Visible = phase != null && phase != "ready";
            restore.Enabled = canChange && phase != null && phase != "ready";
            restore.BackColor = restore.Enabled ? Color.White : Inactive;
            progress.Visible = working;
            AcceptButton = primary.Visible && primary.Enabled ? primary : inspect;
        }

        internal void Present(string folder, Map info, Map result = null, string resolved = null)
        {
            if (path.Text != folder) path.Text = folder;
            ResetView();
            phase = (string)info["phase"];
            blocker = (string)info.Get("blocked");
            reference = (string)info.Get("originalSha256");
            destination = resolved ?? folder;
            migration = Equals(info.Get("migration"), true);
            manual = Equals(info.Get("manual"), true);
            bool ready = phase == "ready" && !manual, active = phase == "active" || manual;
            if (Equals(info.Get("action"), ready ? "adopt" : "rollback"))
                confirmation = info.Get("confirmation") as string;
            bool content = Equals(info.Get("hasContent"), true);
            copy.Visible = ready && blocker == null && Equals(info.Get("canCopy"), true);
            caption.Text = "";
            if (blocker != null && (!active || (blocker != "managed_by_wi" && blocker != "consumer_installed" &&
                                                blocker != "managed_by_tmht" && blocker != "tmht_installed")))
                Status("Change blocked", Explain(blocker), true);
            else if (ready)
            {
                bool restored = result?.Get("phase") as string == "restored";
                string title = reference == null ? "Ready to install" : "Check the previous module";
                Status(restored ? "Restore complete" : title,
                    reference == null ? "No previous module here. Setup will add Adult Enterprise and its manifest."
                                      : "Setup will back up the previous module. Stop if you don't recognize it.");
                if (reference != null)
                {
                    caption.Text = "Previous module SHA-256";
                    hash.Text = reference;
                    hash.Visible = confirm.Visible = true;
                }
                else if (migration)
                {
                    Status("Existing files recognized", "Setup keeps matching files and moves misplaced AE files to the VISE plugin folder.");
                    caption.Text = "Restore returns migrated files to their previous locations.";
                }
                else caption.Text = content ? "Your local library will stay in place." : "Next, add packs with AE Animation Manager.";
                note.Text = restored ? "To go back to a previous version, use its own installer."
                                     : "Keep this installer for verification and restoration.";
            }
            else if (!active)
            {
                Status("Interrupted operation", "Choose Restore to finish rolling back.\n"
                     + "Keep AdultEnterprise.backup until recovery finishes.", true);
                note.Text = "Keep the game closed during recovery.";
            }
            else
            {
                Status("Adult Enterprise installed", "Verify the library before adding Work Issues.");
                caption.Text = content ? "Local library found." : "Next, run AE Animation Manager to add your animation packs.";
                note.Text = blocker == null ? "Restore keeps your library and preferences."
                                             : "Verification is available. Remove dependent mods first if you want to restore.";
                if (manual)
                {
                    Status("Manual installation detected", "The module and manifest already match. Choose Verify library to check your packs.");
                    note.Text = "Verification leaves the existing installation untouched.";
                }
                var data = result?.Get("content") as Map;
                if (data != null && Equals(data.Get("validation"), "catalog"))
                {
                    bool gestures = Equals(data.Get("gestures"), true);
                    Status(gestures ? "Library verified" : "Missing gestures",
                           String.Format(System.Globalization.CultureInfo.InvariantCulture, "The module and manifest match.\n"
                                       + "{0:N0} indexed scenes in {1:N0} definitions. Found {2:N0} clips.",
                                         data["indexed"], data["definitions"], data["clips"]),
                           !gestures);
                    caption.Text = gestures ? "Hug and kiss are available." : "Check your packs and try again.";
                }
                else if (data != null && Equals(data.Get("validation"), "missing"))
                {
                    Status("No animation library", "The module and manifest match. Use AE Animation Manager "
                         + "to build your library, then verify again.", true);
                    caption.Text = "Make sure the catalog includes both gestures.";
                }
            }
            RefreshActions();
        }

        static string Explain(string code)
        {
            switch (code)
            {
                case "managed_by_wi": case "consumer_installed":
                    return "Use Work Issues setup to finish or remove the client before changing AE.";
                case "managed_by_tmht": case "tmht_installed":
                    return "Remove the other AE client with its installer and check again.";
                case "unknown_owner": return "The module or manifest differs. Use its own installer or back it up outside all load folders.";
                case "different_build": return "This receipt is from a different build. Use the installer that created it.";
                case "duplicate_provider": return "Keep only one scene provider. Check mods, plugins and your configured plugin folder.";

                case "runner_required": return "Select a folder with an x64 LARP runtime at its root or in bin. A launcher alone is insufficient.";
                case "ambiguous_runner": return "Found two LARP runtime folders. Keep one runtime location per installation.";
                case "paired_install": return "This pair has a separate installer. Restore the pair with that tool first.";
                case "invalid_config": return "Check [vise] in vise.ini. Enable save, phone and text, frame ticks and the default profiles.";
                case "invalid_plugins": return "Use a safe relative plugins_dir in [vise]. Keep it separate from mods and backups.";
                case "clean_launch": return "Disable Clean Launch in the launcher before installing.";
                case "duplicate_bridge": return "Another ViceHook or XInput proxy was found. Check the VISE installation.";
                case "duplicate_layout": return "AE files exist in two locations. Back up both and leave one copy of each file.";
                case "alternate_location": return "Back up AE files in other load folders. Keep one set next to the ASI.";
                case "path_too_long": return "Use a short local folder name supported by your Windows language settings.";
                case "library_pending": return "Recover the interrupted change in AE Animation Manager first.";
                case "wrong_bundle": case "missing_dependency": return "Install the full VISE 0.9.10 x64 Runner Bundle with its 1.0.2.1 profile.";
                case "wi_busy": return "Work Issues setup is using this folder. Wait, then click Check folder.";
                case "tmht_busy": return "Another client is using this folder. Wait, then click Check folder.";
                case "confirmation_required": case "confirmation_mismatch":
                    return "The folder or files changed. Check the folder again and review the action.";

                case "unsafe_directory": return "Check the LARP folder and the existing plugin folder set in vise.ini.";
                case "unsafe_path": return "Use a local folder without links or junctions.";
                case "running_or_unknown_process": return "Close LARP and the launcher. Setup could not confirm they are closed.";
                case "content_conflict": return "The source library is missing or the destination is already in use.";
                case "content_incomplete": return "Check data\\scenes and the clips in animations.";
                case "busy": return "Another operation is in progress here. Please wait for it to finish.";
                case "base_mismatch": return "The previous module changed. Check the folder and original hash again.";
                case "package_mismatch": return "The embedded files failed verification. Get a fresh copy from Releases.";
                case "pending_transaction": case "recovery_required":
                    return "Check the folder again and click Restore before starting over.";
                case "invalid_transaction": return "Keep the backup. For a previous installation, use its original setup to restore.";
                case "unexpected_file": case "damaged_backup":
                    return "A file differs from the receipt. Keep your files and check the backup.";
                case "io_error": case "access_denied": return "Check free space, folder permissions and open files.";
                default: return "Keep the game closed. Check the folder again before continuing.";
            }
        }

        internal Request Prepare(string operation, Func<string, DialogResult> confirmChange)
        {
            if (working) return null;
            string folder = path.Text.Trim().Trim('"');
            bool adopting = operation == "adopt", restoring = operation == "rollback";
            if (String.IsNullOrWhiteSpace(folder)) return null;
            var request = new Request { Operation = operation, Root = folder, Base = reference,
                Confirmation = confirmation, Full = operation == "verify", Copy = adopting && copy.Checked };
            if (adopting || restoring)
            {
                if (adopting ? phase != "ready" || !primary.Enabled : !restore.Enabled) return null;
                string action = adopting ? ("Install Adult Enterprise " + Build.Version + "?")
                                         : "Restore the previous setup?";
                string effect;
                if (adopting)
                {
                    effect = reference == null ? "Setup will install the module and manifest."
                        : "The module below will be backed up in AdultEnterprise.backup and replaced by AE."
                          + "\n\nSHA-256\n" + reference;
                    if (migration) effect += "\n\nMatching AE files stay in place. Misplaced files, preferences and packs move here from mods.";
                    effect += request.Copy ? "\n\nSetup will copy compatible packs and leave the originals in place."
                                           : migration ? "" : "\n\nYour local packs will stay as they are.";
                }
                else
                {
                    effect = migration ? "Setup will restore AE files to their previous locations.\n" :
                        "Setup will remove the Adult Enterprise module and manifest.\n";
                    effect += reference == null ? "There was no previous provider here."
                                                : "Setup will restore the previous module.\n\nSHA-256\n" + reference;
                    effect += migration ? "\n\nYour preferences and packs are preserved." : "\n\nYour preferences and local packs will stay in place.";
                }
                if (confirmChange(action + "\n\n" + destination + "\n\n" + effect) != DialogResult.Yes) return null;
            }
            return request;
        }

        async Task Run(string operation)
        {
            var request = Prepare(operation, message => MessageBox.Show(this, message, "Adult Enterprise",
                        MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2));
            if (request == null) return;
            IProgress<string> feedback = new Progress<string>(message => { if (working) note.Text = message; });
            working = true;
            RefreshActions();
            note.Text = "Checking folder contents…";
            Map result = null;
            try
            {
                result = await Task.Run(() => Transaction.Run(request, feedback.Report));
                var scan = operation == "inspect" ? request : new Request { Root = request.Root, Operation = "inspect" };
                Map info = scan == request ? result : await Task.Run(() => Transaction.Run(scan));
                Present(request.Root, info, result, scan.CheckedRoot);
            }
            catch (Exception ex)
            {
                string code = Program.Error(ex);
                ResetView();
                Status(result == null ? "Could not complete the operation" : "Done. Could not read the folder again",
                       Explain(code), true);
                caption.Text = "Diagnostic code  ·  " + code;
                note.Text = "Click Check folder to see the current state.";
            }
            finally { working = false; RefreshActions(); }
        }
    }
}
