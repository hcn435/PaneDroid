using System;
using System.Drawing;
using System.Windows.Forms;

namespace ExtDisplay.Tray
{
    /// <summary>
    /// 显示当前连接方式和电脑地址，提示两种安卓应用的名称。

    /// </summary>
    internal sealed class ConnectForm : Form
    {
        private readonly TextBox addressBox;
        private readonly Label statusLabel;

        public ConnectForm(string address, string status)
        {
            Text = "PaneDroid 拓屏 · 连接手机";
            FormBorderStyle = FormBorderStyle.FixedDialog;
            StartPosition = FormStartPosition.CenterScreen;
            MaximizeBox = false;
            MinimizeBox = false;
            ClientSize = new Size(600, 320);
            Font = new Font("Microsoft YaHei UI", 9f);

            statusLabel = new Label();
            statusLabel.SetBounds(16, 12, 568, 20);
            statusLabel.Text = status;

            var addressLabel = new Label();
            addressLabel.SetBounds(16, 46, 130, 20);
            addressLabel.Text = "电脑地址";
            addressBox = MakeBox(150, 44, address);

            var hint = new Label();
            hint.SetBounds(16, 88, 550, 100);
            hint.Text = address.StartsWith("127.")
                ? "请保持数据线连接，并在手机上允许这台电脑进行 USB 调试。\n若未自动显示，请打开「PaneDroid 开发版」或「PaneDroid 拓屏」，选择 USB 并点击「连接并显示」。\n两版同时安装时优先启动正式版。"
                : "打开「PaneDroid 开发版」或「PaneDroid 拓屏」，选择 Wi-Fi 局域网并确认风险。\n画面未经加密，无需配对。请仅在可信、隔离的网络中使用。\n关闭此窗口不会停止串流，请从托盘菜单停止。";
            var copyAddress = MakeButton("复制地址", 410, 42, delegate { Copy(addressBox.Text); });
            var close = MakeButton("关闭", 410, 194, delegate { Close(); });
            close.DialogResult = DialogResult.OK;
            Controls.Add(statusLabel);
            Controls.Add(addressLabel);
            Controls.Add(addressBox);
            Controls.Add(copyAddress);
            Controls.Add(hint);
            Controls.Add(close);
            AcceptButton = close;
            CancelButton = close;
        }

        private static TextBox MakeBox(int x, int y, string value)
        {
            var box = new TextBox();

            box.SetBounds(x, y, 250, 22);
            box.ReadOnly = true;
            box.Text = value;
            return box;
        }

        private static Button MakeButton(string text, int x, int y, EventHandler onClick)
        {
            var button = new Button();
            button.SetBounds(x, y, 150, 26);
            button.Text = text;
            button.Click += onClick;
            return button;
        }

        private void Copy(string value)
        {
            if (string.IsNullOrEmpty(value)) return;
            try
            {
                Clipboard.SetText(value);
                statusLabel.Text = "已复制到剪贴板";
            }
            catch (Exception)
            {
                // 剪贴板被占用时不应关闭窗口。
                statusLabel.Text = "复制失败，请手动选中文本";
            }
        }
    }
}

