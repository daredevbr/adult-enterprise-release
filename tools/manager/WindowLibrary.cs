// SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Threading;
using System.Windows.Forms;

namespace AdultEnterprise.Setup
{
    internal sealed partial class Window
    {
        string installKey, baseError;
        bool downloading, baseReady, partialLibrary;
        CancellationTokenSource cancellation;
        bool NeedsBase => installKey != null;
        string BaseButton => baseError == null ? T("Instalar base", "Install base") : T("Tentar novamente", "Retry");
        string BaseInfo => T(
            "O instalador baixará a base OStimNG do repositório VersuchDrei/OStimNG no GitHub (110 MB). " +
            "Vai conferir o arquivo, converter as animações neste computador e guardar a base para futuros complementos.",
            "Setup will download the OStimNG base from VersuchDrei/OStimNG on GitHub (110 MB). " +
            "It will check the file, convert the animations locally and keep the base for future add-ons.");

        string PartialInfo => T("Há arquivos de biblioteca nesta pasta. O instalador vai preservá-los. Confira a instalação no Gerenciador de Animações.",
                                "This folder contains library files. Setup will keep them. Check the installation in the Animation Manager.");

        string BaseMessage(string key)
        {
            switch (key)
            {
                case "base_cancelled":
                    return T("Download cancelado. A biblioteca ainda não foi instalada.",
                             "Download cancelled. The library has not been installed yet.");
                case "base_network": case "base_incomplete":
                    return T("O download da base OStim não terminou. Confira a conexão com o GitHub e tente novamente.",
                             "The OStim download did not finish. Check your connection to GitHub and try again.");
                case "base_integrity":
                    return T("O arquivo recebido não confere com a versão verificada. A conversão foi interrompida. Confira se há um instalador atualizado.",
                             "The file does not match the verified release. Conversion stopped. Check for an updated installer.");
                case "base_inspect": case "base_changed": case "confirmation_mismatch":
                    return T("Não foi possível confirmar a pasta vazia. Use Ler pasta e confira o destino antes de continuar.",
                             "Could not confirm an empty library. Scan the folder and check the destination before continuing.");
                case "base_space":
                    return T("Libere pelo menos 2 GB na unidade do jogo e tente novamente.",
                             "Free at least 2 GB on the game drive and try again.");
                case "base_busy":
                    return T("O Windows não liberou os arquivos. Feche os programas que usam a pasta e confira as permissões.",
                             "Windows could not access the files. Close apps using the folder and check permissions.");
                case "base_io": case "base_convert":
                    return T("Não foi possível concluir a biblioteca. Confira o espaço livre e a permissão de gravação. Mantenha o jogo e o launcher fechados.",
                             "Could not finish the library. Check free space and write access. Keep the game and launcher closed.");
                case "base_verify":
                    return T("A base foi processada, mas a verificação não terminou. Use Verificar biblioteca antes de jogar.",
                             "The base was processed but verification did not finish. Use Verify library before playing.");
                default: return Explain(key);
            }
        }

        void CancelDownload()
        {
            if (!downloading || cancellation == null) return;
            cancellation.Cancel();
            note.Text = T("Cancelando o download…", "Cancelling download…");
            RefreshActions();
        }

        internal void ShowProgress(string message)
        {
            const string prefix = "base_download/";
            bool download = message.StartsWith(prefix, StringComparison.Ordinal);
            if (downloading != download)
            {
                downloading = download;
                progress.Style = download ? ProgressBarStyle.Continuous : ProgressBarStyle.Marquee;
                RefreshActions();
            }
            if (download)
            {
                int percent;
                if (!Int32.TryParse(message.Substring(prefix.Length), out percent) || percent < 0 || percent > 100)
                    return;
                progress.Value = percent;
                Status(T("Baixando a base OStim", "Downloading the OStim base"),
                       T("Origem oficial no GitHub  ·  VersuchDrei/OStimNG", "Official GitHub source  ·  VersuchDrei/OStimNG"));
                caption.Text = T("A conversão começará automaticamente.", "Conversion will start automatically.");
                note.Text = String.Format(T("{0}% de 110 MB", "{0}% of 110 MB"), percent);
                return;
            }
            switch (message)
            {
                case "base_inspect":
                    Status(T("Preparando a biblioteca", "Preparing the library"),
                           T("Conferindo a pasta e a instalação do AE.", "Checking the folder and AE installation."));
                    break;
                case "base_hash":
                    Status(T("Conferindo o download", "Checking the download"),
                           T("Verificando a integridade do arquivo OStimNG.", "Verifying the OStimNG archive."));
                    break;
                case "base_retry":
                    Status(T("Conferindo a pasta novamente", "Checking the folder again"),
                           T("O Windows bloqueou um arquivo. Tentaremos novamente com o ZIP já baixado.",
                             "Windows blocked access to a file. Setup will retry with the downloaded ZIP."));
                    break;
                case "base_convert":
                    Status(T("Convertendo as animações", "Converting animations"),
                           T("A conversão ocorre neste computador e pode levar alguns minutos.",
                             "Conversion runs on this computer and may take a few minutes."));
                    break;
                case "base_verify":
                    Status(T("Verificando a biblioteca", "Verifying the library"),
                           T("Conferindo as cenas, os clipes e os gestos instalados.",
                             "Checking installed scenes, clips and gestures."));
                    break;
                default: note.Text = ProgressText(message); return;
            }
            hash.Visible = confirm.Visible = copy.Visible = false;
            caption.Text = "";
            note.Text = T("Mantenha o jogo e o launcher fechados até terminar.",
                          "Keep the game and launcher closed until setup finishes.");
        }
    }
}
