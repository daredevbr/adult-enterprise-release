// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Drawing;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace AdultEnterprise.Setup
{
    internal sealed partial class Window : Form
    {
        static readonly Color Ink = Color.FromArgb(24, 42, 49);
        static readonly Color Muted = Color.FromArgb(79, 99, 105);
        static readonly Color Teal = Color.FromArgb(0, 101, 90);
        static readonly Color Alert = Color.FromArgb(159, 65, 26);
        static readonly Color Tint = Color.FromArgb(226, 244, 239);
        static readonly Color Paper = Color.FromArgb(246, 248, 248);
        static readonly Color Inactive = Color.FromArgb(222, 229, 229);
        static readonly float Density = SystemDensity();
        readonly RadioButton portuguese, english;
        readonly Label subtitle, edition, languageLabel, folderLabel, guidance;
        readonly TextBox path, hash;
        readonly Label state, detail, note, caption;
        readonly CheckBox confirm, copy;
        readonly Button choose, inspect, primary, restore;
        readonly Panel bar;
        readonly ProgressBar progress;
        string phase, reference, blocker, confirmation, destination;
        bool manual, migration, restored, content, working;
        Map library;
        string error;
        bool completed;

        bool Portuguese => portuguese.Checked;
        string T(string pt, string en) => Portuguese ? pt : en;
        string Install => T("Instalar", "Install");
        bool Active => phase == "active" || manual;
        bool Ready => phase == "ready" && !manual;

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

        static RadioButton LanguageButton(Control owner, string label, int x, int width)
        {
            var option = Place(owner, new RadioButton { Text = label, Appearance = Appearance.Button,
                TextAlign = ContentAlignment.MiddleCenter, FlatStyle = FlatStyle.Flat, BackColor = Ink,
                Cursor = Cursors.Hand, Font = new Font("Segoe UI Semibold", 9.5f) }, x, 39, width, 32);
            option.FlatAppearance.BorderColor = Color.FromArgb(124, 223, 191);
            option.FlatAppearance.CheckedBackColor = option.FlatAppearance.BorderColor;
            return option;
        }

        static void Highlight(RadioButton option)
        {
            option.ForeColor = option.Checked ? Ink : Color.White;
            option.FlatAppearance.MouseOverBackColor = option.Checked ? option.FlatAppearance.CheckedBackColor : Teal;
        }

        internal Window()
        {
            SuspendLayout();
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
            Title(top, "Adult Enterprise", 90, 12, 212, 38, 18, Color.White, true);
            subtitle = Title(top, "", 93, 48, 209, 24, 10, Color.FromArgb(196, 217, 218));
            languageLabel = Title(top, "", 308, 14, 204, 22, 9, monogram.BackColor, true);
            portuguese = LanguageButton(top, "Português (Brasil)", 310, 130);
            english = LanguageButton(top, "English", 439, 78);
            portuguese.Checked = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "pt";
            english.Checked = !portuguese.Checked;
            edition = Title(top, "", 529, 19, 167, 29, 9, monogram.BackColor, true);
            edition.TextAlign = ContentAlignment.MiddleRight;
            Title(top, Build.Version + "    /    Windows x64", 529, 44, 167, 24, 10, Color.White)
                .TextAlign = ContentAlignment.MiddleRight;

            folderLabel = Title(this, "", 25, 106, 663, 26, 11, Ink, true);
            guidance = Title(this, "", 26, 133, 672, 26, 10, Muted);
            var field = Place(this, new Panel { BackColor = Color.White, BorderStyle = BorderStyle.FixedSingle },
                              28, 168, 423, 39);
            path = Place(field, new TextBox { BorderStyle = BorderStyle.None,
                Font = new Font("Segoe UI", 10.5f), ForeColor = Ink }, 9, 8, 402, 24);
            choose = ActionButton(this, "", 461, 168, 105);
            inspect = ActionButton(this, "", 576, 168, 120);

            var card = Place(this, new Panel { BackColor = Color.White }, 28, 228, 668, 201);
            bar = Place(card, new Panel { BackColor = Teal }, 0, 0, 5, 201);
            state = Title(card, "", 20, 11, 630, 31, 12, Ink, true);
            detail = Title(card, "", 21, 44, 628, 49, 10, Muted);
            detail.TextAlign = ContentAlignment.TopLeft;
            caption = Title(card, "", 21, 96, 625, 25, 9.5f, Muted, true);
            hash = Place(card, new TextBox { ReadOnly = true, BackColor = Color.White,
                ForeColor = Ink, BorderStyle = BorderStyle.None, Font = new Font("Consolas", 10.5f) },
                24, 122, 617, 25);
            confirm = Place(card, new CheckBox(), 24, 143, 620, 25);
            copy = Place(card, new CheckBox(), 24, 170, 620, 25);

            progress = Place(this, new ProgressBar { Style = ProgressBarStyle.Marquee,
                MarqueeAnimationSpeed = 25, Visible = false }, 28, 439, 668, 4);
            note = Title(this, "", 26, 448, 666, 27, 9.5f, Muted);
            restore = ActionButton(this, "", 28, 484, 130);
            primary = ActionButton(this, Install, 484, 484, 212, true);

            portuguese.CheckedChanged += (s, e) => { if (portuguese.Checked) Localize(); };
            english.CheckedChanged += (s, e) => { if (english.Checked) Localize(); };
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
                    Description = T("Escolha a pasta do VODKA, do LARP ou a subpasta bin do More Better",
                            "Choose the VODKA or LARP folder, or the bin folder in More Better"),
                    ShowNewFolderButton = false })
                {
                    if (picker.ShowDialog(this) != DialogResult.OK) return;
                    path.Text = picker.SelectedPath;
                    await Run("inspect");
                }
            };
            inspect.Click += async (s, e) => await Run("inspect");
            confirm.CheckedChanged += (s, e) => RefreshActions();
            copy.CheckedChanged += (s, e) => { if (!working) Describe(); };
            primary.Click += async (s, e) =>
            {
                if (working) { CancelDownload(); return; }
                await Run(Active ? (NeedsBase ? "install" : "verify") : "adopt");
            };
            restore.Click += async (s, e) => await Run("rollback");
            FormClosing += (s, e) => { e.Cancel = working; if (working) CancelDownload(); };
            Localize();
            ResetView();
            ResumeLayout(true);
        }

        // The language selector never changes the inspected destination, consent or operation.
        void Localize()
        {
            Text = "Adult Enterprise  ·  " + (T("Gerenciador", "Manager"));
            subtitle.Text = T("Gerenciador portátil", "Portable manager");
            edition.Text = T("EDIÇÃO DO JOGADOR", "PLAYER EDITION");
            languageLabel.Text = T("IDIOMA", "LANGUAGE");
            Highlight(portuguese);
            Highlight(english);
            folderLabel.Text = path.AccessibleName = T("Pasta do LARP ou VODKA", "LARP or VODKA folder");
            guidance.Text = T("Feche o jogo e o launcher. Recomendamos VISE 1.1.0 ou mais recente.",
                    "Close the game and launcher. We recommend VISE 1.1.0 or later.");
            choose.Text = T("Escolher…", "Browse…");
            inspect.Text = T("Ler pasta", "Scan folder");
            restore.Text = T("Restaurar", "Restore");
            hash.AccessibleName = T("SHA-256 da base anterior", "Previous module SHA-256");
            confirm.Text = T("Conferi esse SHA-256 com uma referência de confiança.",
                             "I checked this SHA-256 against a trusted reference.");
            copy.Text = T("Copiar os pacotes locais do provedor anterior.", "Copy local packs from the previous provider.");
            Describe();
            RefreshActions();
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
            installKey = baseError = null;
            baseReady = partialLibrary = false;
            manual = migration = restored = content = completed = false;
            error = null;
            library = null;
            hash.Text = "";
            hash.Visible = confirm.Visible = copy.Visible = false;
            confirm.Checked = copy.Checked = false;
            Describe();
            RefreshActions();
        }

        void RefreshActions()
        {
            portuguese.Enabled = english.Enabled = choose.Enabled = path.Enabled = !working;
            inspect.Enabled = !working && !String.IsNullOrWhiteSpace(path.Text);
            confirm.Enabled = copy.Enabled = !working;
            primary.Text = Active ? (NeedsBase ? BaseButton : T("Verificar biblioteca", "Verify library")) : Install;
            primary.Visible = Ready || Active;
            bool canChange = !working && blocker == null && confirmation != null;
            primary.Enabled = !working && (Active || (Ready && canChange &&
                              (reference == null || confirm.Checked)));
            primary.BackColor = primary.Enabled ? Teal : Inactive;
            primary.FlatAppearance.BorderColor = primary.BackColor;
            restore.Visible = phase != null && phase != "ready";
            restore.Enabled = canChange && phase != null && phase != "ready";
            restore.BackColor = restore.Enabled ? Color.White : Inactive;
            progress.Visible = working;
            if (working && downloading)
            {
                primary.Text = T("Cancelar download", "Cancel download");
                primary.Enabled = !cancellation.IsCancellationRequested;
                primary.Visible = true;
                primary.BackColor = primary.FlatAppearance.BorderColor = Teal;
            }
            AcceptButton = working ? null : primary.Visible && primary.Enabled ? primary : inspect;
        }

        internal void Present(string folder, Map info, Map result = null, string resolved = null)
        {
            if (path.Text != folder) path.Text = folder;
            ResetView();
            phase = (string)info["phase"];
            blocker = (string)info.Get("blocked");
            reference = (string)info.Get("originalSha256");
            destination = resolved ?? folder;
            manual = Equals(info.Get("manual"), true);
            migration = Equals(info.Get("migration"), true);
            if (Equals(info.Get("action"), Ready ? "adopt" : "rollback"))
                confirmation = info.Get("confirmation") as string;
            content = Equals(info.Get("hasContent"), true);
            restored = result?.Get("phase") as string == "restored";
            library = result?.Get("content") as Map;
            if (Equals(info.Get("needsBase"), true) && blocker == null)
                installKey = info.Get("installConfirmation") as string;
            baseError = result?.Get("baseError") as string;
            baseReady = result?.Get("baseRevision") != null;
            partialLibrary = Equals(info.Get("partialLibrary"), true);
            copy.Visible = Ready && blocker == null && Equals(info.Get("canCopy"), true);
            if (Ready && blocker == null && reference != null)
            {
                hash.Text = reference;
                hash.Visible = confirm.Visible = true;
            }
            Describe();
            RefreshActions();
        }

        void Describe()
        {
            if (error != null)
            {
                Status(completed ? T("Concluído, mas a nova leitura falhou", "Done, but the new scan failed")
                                 : T("Operação não concluída", "Operation incomplete"), Explain(error), true);
                caption.Text = T("Código de diagnóstico", "Diagnostic code") + "  ·  " + error;
                note.Text = T("Use Ler pasta para conferir o estado atual.", "Use Scan folder to check the current state.");
                return;
            }
            note.Text = T("Ler pasta só consulta os arquivos. Você confirma cada alteração.",
                    "Scan folder only reads files. You approve each change.");
            caption.Text = "";
            if (phase == null)
            {
                Status(T("Antes de começar", "Before you start"),
                       T("Para trocar a versão, retire os mods dependentes pelos gerenciadores deles.\n" +
                         "Para retirar o AE anterior, use a edição que o instalou.",
                         "Before switching versions, remove dependent mods using their own managers.\n" +
                         "To remove an older AE version, use the manager that installed it."));
                caption.Text = T("A restauração mantém as preferências e os pacotes do jogador.",
                                 "Restoring keeps your settings and packs.");
            }
            else if (blocker != null && (!Active || (blocker != "managed_by_wi" && blocker != "consumer_installed" &&
                                                     blocker != "managed_by_tmht" && blocker != "tmht_installed")))
                Status(T("Troca bloqueada", "Changes blocked"), Explain(blocker), true);
            else if (Ready)
            {
                string title = reference == null ? T("Pronto para instalar", "Ready to install")
                                      : T("Confira o módulo anterior", "Check the previous module");
                Status(restored ? T("Restauração concluída", "Restore complete") : title,
                    reference == null
                        ? T("Não há módulo anterior nesta pasta. O gerenciador vai incluir o Adult Enterprise e o manifesto.",
                            "This folder has no previous module. The manager will add Adult Enterprise and its manifest.")
                        : T("A base anterior será guardada para restauração. Se você não reconhecer o arquivo, interrompa a troca.",
                            "A backup of the previous module will be kept. If you don't recognize the file, stop here."));
                if (reference != null) caption.Text = hash.AccessibleName;
                else if (migration)
                {
                    Status(T("Arquivos reconhecidos", "Existing files found"),
                           T("Os arquivos do AE em mods serão movidos para a pasta de plugins do VISE.",
                             "AE files in mods will move to the VISE plugins folder."));
                    caption.Text = T("Restaurar devolve os itens movidos às pastas de origem.",
                                     "Restore returns these files to their original folders.");
                }
                else if (partialLibrary) Status(title, PartialInfo);
                else if (NeedsBase && !copy.Checked)
                    caption.Text = T("O instalador baixará a base OStim do GitHub (110 MB) e fará a conversão aqui.",
                                     "Setup will download the OStim base from GitHub (110 MB) and convert it locally.");
                else caption.Text = content || copy.Checked ? T("Biblioteca local preservada.", "Local library preserved.")
                    : T("Após instalar o AE, adicione os pacotes no Gerenciador de Animações.",
                        "After installing AE, add packs with the Animation Manager.");
                note.Text = restored
                    ? T("Para voltar a uma versão anterior, use os gerenciadores daquela entrega.",
                        "To return to an earlier version, use the managers from that release.")
                    : T("O gerenciador preserva os arquivos do WI e do TMHT.", "The manager keeps WI and TMHT files intact.");
            }
            else if (!Active)
            {
                Status(T("Operação interrompida", "Operation interrupted"),
                       T("Escolha Restaurar para concluir o retorno à situação anterior.\nMantenha a pasta AdultEnterprise.backup até o fim.",
                         "Choose Restore to finish returning to the previous state.\nKeep the AdultEnterprise.backup folder until the end."), true);
                note.Text = T("Deixe o jogo fechado enquanto a recuperação estiver pendente.",
                              "Keep the game closed until recovery is complete.");
            }
            else DescribeLibrary();
        }

        void DescribeLibrary()
        {
            string title = manual ? T("Instalação manual", "Manual installation")
                                  : T("Adult Enterprise instalado", "Adult Enterprise installed");
            note.Text = blocker != null ? Explain(blocker)
                : manual ? T("A verificação preserva a instalação atual.", "Verification leaves the installation unchanged.")
                         : T("A restauração mantém a biblioteca local e as preferências.",
                             "Restoring keeps your local library and settings.");
            if (baseError != null)
            {
                Status(title, BaseMessage(baseError), baseError != "base_cancelled");
                caption.Text = NeedsBase ? T("Tente novamente sem reinstalar o AE.", "Try again without reinstalling AE.")
                    : T("Confira a biblioteca antes de continuar.", "Check the library before continuing.");
                if (blocker == null) note.Text = T("Diagnóstico", "Diagnostic") + "  ·  " + baseError;
            }
            else if (Equals(library?.Get("validation"), "catalog"))
            {
                bool gestures = Equals(library.Get("gestures"), true);
                Status(gestures ? T("Biblioteca verificada", "Library verified") : T("Faltam gestos", "Missing gestures"),
                    String.Format(CultureInfo.GetCultureInfo(T("pt-BR", "en-US")),
                        T("O módulo e o manifesto conferem.\n{0:N0} cenas indexadas em {1:N0} definições. {2:N0} trilhas encontradas.",
                          "Module and manifest verified.\n{0:N0} scenes indexed from {1:N0} definitions. {2:N0} clips found."),
                        library["indexed"], library["definitions"], library["clips"]), !gestures);
                caption.Text = gestures ? T("Abraço e beijo encontrados.", "Hug and kiss found.")
                    : T("Confira os pacotes e verifique novamente.", "Check your packs and verify again.");
                if (baseReady && gestures)
                {
                    state.Text = T("Adult Enterprise e biblioteca instalados", "Adult Enterprise and library installed");
                    detail.Text = String.Format(CultureInfo.GetCultureInfo(T("pt-BR", "en-US")),
                        T("Tudo pronto para jogar. A base OStim inclui {0:N0} cenas e {1:N0} clipes de animação.",
                          "Ready to play. The OStim base includes {0:N0} scenes and {1:N0} animation clips."),
                        library["indexed"], library["clips"]);
                    caption.Text = T("Para adicionar outros pacotes, abra o Gerenciador de Animações.",
                                     "To add more packs, open the Animation Manager.");
                }
            }
            else if (partialLibrary)
            {
                Status(title, PartialInfo, true);
                caption.Text = T("Arquivos preservados. O download automático não foi iniciado.",
                                 "Files preserved. The automatic download did not start.");
            }
            else if (NeedsBase)
            {
                Status(title, T("Falta apenas a biblioteca. Clique em Instalar base para baixar a base OStim do GitHub (110 MB) e convertê-la neste computador.",
                                "Only the library is missing. Choose Install base to download the OStim base from GitHub (110 MB) and convert it on this computer."));
                caption.Text = T("O módulo já está instalado. Suas preferências serão mantidas.",
                                 "The module is already installed. Your settings will be kept.");
            }
            else if (Equals(library?.Get("validation"), "missing") || (library == null && !content))
            {
                Status(title, T("A biblioteca ainda está vazia.\nUse o Gerenciador de Animações para instalar a base OStim e os pacotes que quiser.",
                        "Your library is empty.\nUse the Animation Manager to install the OStim base and any add-on packs you want."));
                caption.Text = T("Abra AE-Animation-Manager.exe e escolha a mesma pasta.",
                        "Open AE-Animation-Manager.exe and choose the same folder.");
            }
            else
            {
                Status(title, T("Use Verificar biblioteca para conferir os pacotes antes de instalar os mods compatíveis.",
                                "Use Verify library to check your packs before installing compatible mods."));
                caption.Text = T("Biblioteca local encontrada.", "Local library found.");
            }
        }

        string Explain(string code)
        {
            switch (code)
            {
                case "managed_by_wi": case "consumer_installed":
                    return T("Para alterar o AE, remova o Work Issues pelo gerenciador dele.",
                             "To change AE, remove Work Issues using its own manager.");
                case "managed_by_tmht": case "tmht_installed":
                    return T("Para alterar o AE, remova o TMHT pelo gerenciador dele.",
                             "To change AE, remove TMHT using its own manager.");
                case "unknown_owner":
                    return T("Já existe um módulo ou manifesto sem recibo. Confira a origem dos arquivos.",
                             "A module or manifest has no installation record. Check where the files came from.");
                case "different_build":
                    return T("O recibo é de outra compilação. Use o gerenciador que instalou o módulo.",
                             "The record belongs to another build. Use the manager that installed this module.");
                case "duplicate_provider":
                    return T("Há outro provedor em uma pasta de carga. Confira mods e a pasta de plugins.",
                             "Another provider was found. Check mods and the plugins folder.");

                case "runner_required":
                    return T("Escolha a pasta com vodka.exe ou larp.exe. No More Better, também pode escolher a pasta acima de bin.",
                             "Choose the folder with vodka.exe or larp.exe. In More Better, you can also select the parent folder of bin.");
                case "ambiguous_runner":
                    return T("Há mais de uma instalação nesta pasta. Separe os runners e selecione apenas um.",
                             "Multiple installations found. Put the runners in separate folders and choose just one.");
                case "paired_install":
                    return T("Restaure o par existente pelo gerenciador que o instalou.",
                             "Restore the existing pair using the manager that installed it.");
                case "invalid_config":
                    return T("Confira [vise] no vise.ini, os serviços de gravação, telefone e texto e o perfil padrão.",
                             "Check [vise] in vise.ini, the save, phone and text services, and the default profile.");
                case "invalid_plugins":
                    return T("Use plugins_dir relativo em [vise], separado de mods e das cópias de segurança.",
                             "Use a relative plugins_dir in [vise], separate from mods and backups.");
                case "clean_launch":
                    return T("Desative Clean Launch no launcher antes de instalar.",
                             "Turn off Clean Launch in the launcher before installing.");
                case "duplicate_layout":
                    return T("Existem cópias em mais de uma pasta. Guarde ambas e deixe só uma de cada arquivo.",
                             "Files exist in more than one folder. Back up both copies and keep one of each file.");
                case "alternate_location":
                    return T("Guarde os arquivos do AE de outras pastas. Deixe um único conjunto ao lado do módulo.",
                             "Back up AE files in other folders. Keep a single set alongside the module.");
                case "library_pending":
                    return T("Conclua a operação interrompida no Gerenciador de Animações.",
                             "Finish the interrupted operation in the Animation Manager.");
                case "missing_dependency": case "wrong_bundle":
                    return T("Confira a instalação do VISE x64 e o perfil do jogo. Recomendamos VISE 1.1.0 ou mais recente.",
                             "Check your VISE x64 installation and game profile. We recommend VISE 1.1.0 or later.");
                case "package_conflict":
                    return T("Um pacote ativo do VISE já declara o AE ou o WI. Confira vise.mod.json em packages antes de instalar.",
                             "An active VISE pack already declares AE or WI. Check vise.mod.json in packages before installing.");
                case "duplicate_bridge":
                    return T("Há um ViceHook adicional em mods ou plugins. Confira a origem do arquivo.",
                             "An extra ViceHook was found in mods or plugins. Check where it came from.");
                case "wi_busy":
                    return T("O gerenciador do Work Issues está usando essa pasta. Aguarde e use Ler pasta.",
                             "The Work Issues manager is using this folder. Wait and select Scan folder.");
                case "tmht_busy":
                    return T("O gerenciador do TMHT está usando essa pasta. Aguarde e use Ler pasta.",
                             "The TMHT manager is using this folder. Wait and select Scan folder.");








                case "confirmation_required": case "confirmation_mismatch": case "no_transaction":
                case "changed_during_scan": case "changed_during_staging": case "changed_during_verification":
                    return T("A pasta ou os arquivos mudaram. Leia a pasta novamente e confira a operação.",
                             "The folder or its files changed. Scan the folder again and review the operation.");
                case "path_too_long":
                    return T("Use um caminho curto compatível com o idioma do Windows.",
                             "Use a shorter path supported by your Windows language settings.");
                case "unsafe_directory":
                    return T("Confira a pasta do jogo e a pasta dos módulos.", "Check the game and module folders.");
                case "unsafe_path":
                    return T("Confira se os arquivos são locais e se há links ou redirecionamentos na pasta.",
                             "Make sure the files are local and check the folder for links and redirects.");
                case "running_or_unknown_process":
                    return T("Feche o jogo e o launcher. Não foi possível confirmar que estão fechados.",
                             "Close the game and launcher. The manager could not confirm both are closed.");
                case "content_missing": case "content_conflict":
                    return T("A biblioteca de origem não foi encontrada ou já existe uma no destino.",
                             "The source library is missing or the destination already contains a library.");
                case "content_incomplete":
                    return T("Confira as definições em data\\scenes e as trilhas em animations.",
                             "Check the definitions in data\\scenes and the clips in animations.");
                case "busy":
                    return T("Já existe uma operação em andamento nessa pasta. Aguarde a conclusão.",
                             "Another operation is using this folder. Wait for it to finish.");
                case "base_mismatch":
                    return T("O módulo anterior mudou. Confira novamente a pasta e a referência da base.",
                             "The previous module changed. Check the folder and the reference hash again.");
                case "package_mismatch":
                    return T("O executável não passou na conferência. Use uma cópia íntegra do pacote.",
                             "The executable failed verification. Use an intact copy of the package.");
                case "pending_transaction": case "recovery_required": case "restore_failed":
                    return T("Confira a pasta novamente e use Restaurar antes de preparar outra troca.",
                             "Scan the folder again and use Restore before making another change.");
                case "unexpected_file": case "invalid_transaction": case "damaged_backup": case "invalid_layout":
                    return T("Um arquivo diverge do registro. Preserve os arquivos e confira a cópia de segurança.",
                             "A file differs from the record. Keep your files and check the backup.");
                case "io_error": case "access_denied": case "short_read":
                    return T("Confira o espaço livre, o acesso à pasta e os arquivos em uso.",
                             "Check free space, folder permissions and files in use.");
                default:
                    return T("Mantenha o jogo fechado. Confira a pasta novamente antes de continuar.",
                             "Keep the game closed. Check the folder again before continuing.");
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
            if (operation == "install")
            {
                if (!Active || !NeedsBase || !primary.Enabled) return null;
                request.Base = null;
                request.Confirmation = installKey;
                if (confirmChange(T("Instalar a base OStim?", "Install the OStim base?") +
                    "\n\n" + destination + "\n\n" + BaseInfo) != DialogResult.Yes) return null;
            }
            if (adopting || restoring)
            {
                if (adopting ? phase != "ready" || !primary.Enabled : !restore.Enabled) return null;
                string action = adopting
                    ? (T("Instalar o Adult Enterprise ", "Install Adult Enterprise ") + Build.Version + "?")
                    : T("Restaurar a situação anterior?", "Restore the previous installation?");
                string effect;
                if (adopting)
                {
                    effect = reference == null
                        ? T("O módulo e o manifesto serão instalados.", "The module and manifest will be installed.")
                        : T("A base abaixo será guardada em AdultEnterprise.backup e substituída pelo Adult Enterprise.",
                            "The module below will be backed up in AdultEnterprise.backup and replaced by Adult Enterprise.")
                          + "\n\nSHA-256\n" + reference;
                    if (migration) effect += "\n\n" + T("Os itens do AE em mods serão movidos para a pasta selecionada.",
                                                        "AE files in mods will move to the selected folder.");

                    effect += "\n\n" + T("Recomendamos VISE 1.1.0 ou mais recente. Outras versões podem não funcionar.",
                                         "We recommend VISE 1.1.0 or later. Other versions may not work.");

                    if (request.Copy)
                        effect += "\n\n" + T("Os pacotes compatíveis serão copiados. Os originais serão mantidos.",
                                             "Compatible packs will be copied. The originals will be kept.");
                    else if (NeedsBase)
                    {
                        request.Operation = "install";
                        request.Confirmation = installKey;
                        effect += "\n\n" + BaseInfo;
                    }
                    else if (!migration)
                        effect += "\n\n" + T("Os pacotes locais permanecerão como estão.", "Local packs will stay as they are.");
                }
                else
                {
                    effect = migration ? T("O AE voltará à disposição anterior.", "AE files will return to their previous locations.")
                        : T("O módulo e o manifesto do Adult Enterprise serão retirados.",
                            "The Adult Enterprise module and manifest will be removed.");
                    effect += "\n" + (reference == null
                        ? T("Não havia provedor anterior nesta pasta.", "There was no previous provider in this folder.")
                        : T("A base anterior será restaurada.", "The previous module will be restored.") + "\n\nSHA-256\n" + reference);
                    effect += "\n\n" + T("Preferências e pacotes locais serão mantidos.", "Your settings and local packs will be kept.");
                }
                if (confirmChange(action + "\n\n" + destination + "\n\n" + effect) != DialogResult.Yes) return null;
            }
            return request;
        }

        // System message boxes use the Windows language even after a language switch.
        internal Form ChangeDialog(string message, bool adopting)
        {
            int split = message.IndexOf("\n\n", StringComparison.Ordinal);
            string body = message.Substring(split + 2).Replace("\n", "\r\n");
            int height = Math.Min(330, Math.Max(145, (int)Math.Ceiling(
                TextRenderer.MeasureText(body, Font, new Size(Px(530), Int32.MaxValue),
                    TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix).Height / Density) + 20));
            var dialog = new Form {
                AutoScaleMode = AutoScaleMode.None, Text = "Adult Enterprise", Font = Font,
                BackColor = Paper, ForeColor = Ink, FormBorderStyle = FormBorderStyle.FixedDialog,
                StartPosition = FormStartPosition.CenterParent, ShowIcon = false, ShowInTaskbar = false,
                MinimizeBox = false, MaximizeBox = false, ClientSize = new Size(Px(608), Px(height + 138)) };
            Title(dialog, message.Substring(0, split), 22, 15, 565, 32, 12, Ink, true);
            Place(dialog, new TextBox { ReadOnly = true, Multiline = true, BorderStyle = BorderStyle.None,
                ScrollBars = ScrollBars.Vertical, BackColor = Paper, ForeColor = Ink, Text = body,
                AccessibleName = T("Alterações", "Changes") }, 24, 58, 560, height);
            var cancel = ActionButton(dialog, T("Cancelar", "Cancel"), 24, height + 76, 120);
            var apply = ActionButton(dialog, adopting ? (Active && NeedsBase ? BaseButton : Install) : restore.Text,
                                     395, height + 76, 189, true);
            cancel.DialogResult = DialogResult.Cancel;
            apply.DialogResult = DialogResult.Yes;
            dialog.CancelButton = dialog.AcceptButton = cancel;
            dialog.ActiveControl = cancel;
            return dialog;
        }

        internal string ProgressText(string message)
        {
            if (Portuguese) return message;
            const string copying = "Copiando dados locais…";
            const string checking = "Conferindo cenas e trilhas…";
            if (message.StartsWith(copying, StringComparison.Ordinal))
                return "Copying local data…" + message.Substring(copying.Length);
            if (message.StartsWith(checking, StringComparison.Ordinal))
                return "Checking scenes and clips…" + message.Substring(checking.Length);
            if (message == "Verificando a estrutura da biblioteca…") return "Checking library structure…";
            if (message == "Conferindo as cópias de segurança…") return "Checking backups…";
            return "Checking files…";
        }

        async Task Run(string operation)
        {
            var request = Prepare(operation, message =>
            {
                using (var dialog = ChangeDialog(message, operation != "rollback")) return dialog.ShowDialog(this);
            });
            if (request == null) return;
            var token = cancellation = new CancellationTokenSource();
            IProgress<string> feedback = new Progress<string>(message =>
            {
                if (working && cancellation == token) ShowProgress(message);
            });
            working = true;
            RefreshActions();
            note.Text = T("Conferindo os arquivos da pasta…", "Checking files in this folder…");
            Map result = null;
            try
            {
                result = await Task.Run(() => Program.Execute(request, feedback.Report, token.Token));
                var scan = operation == "inspect" ? request : new Request { Root = request.Root, Operation = "inspect" };
                Map info = scan == request ? result : await Task.Run(() => Transaction.Run(scan));
                Present(request.Root, info, result, scan.CheckedRoot);
            }
            catch (Exception ex)
            {
                ResetView();
                error = Program.Error(ex);
                completed = result != null;
                Describe();
            }
            finally
            {
                working = downloading = false;
                progress.Style = ProgressBarStyle.Marquee;
                cancellation = null;
                token.Dispose();
                RefreshActions();
            }
        }
    }
}
