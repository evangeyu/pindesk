<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<!-- SPDX-FileCopyrightText: 2026 EvangeYu -->
<!-- SPDX-License-Identifier: MIT -->
<TS version="2.1" language="zh_CN" sourcelanguage="en">
<context>
    <name>pindesk</name>
    <message>
        <source>Usage: pindesk [command] [options]

  (no command), background   start the background process (tray / management window)
  capture                    select a region and pin it to the desktop (on any monitor)
      --copy                 also copy it to the clipboard
      --copy-only            only copy it, no pin
      --include-pins         keep existing pins in the picture (by default they step aside)
  pin &lt;image file&gt;...        pin image files to the desktop
  paste                      pin the image on the clipboard
  toggle                     hide all pins / show those that were just hidden
  undo-close                 reopen the last closed pin
  manage                     open the management window
  cancel                     cancel the capture in progress
  list [--json]              list the pins and the current state
  save &lt;number|id&gt; &lt;file&gt;    save a pin in its original pixels (the extension decides the format)
  close &lt;number|id|all&gt;      close pins
  doctor [--json]            report the capture method, the kind of pin windows and the monitors
  clear-session              delete the session saved by this program (exported files stay)
  install                    set everything up: launcher entry (on KDE also the permission to capture
                             screen by screen), start at login, and start the background process now,
                             which registers global shortcuts with the desktop
                             (none on Windows by default; set them under “Options → Global hotkeys…” in the tray menu)
      --no-autostart         do not start at login
  uninstall                  end the background process and remove the entry, the start at login and the shortcuts
      --purge                also delete the settings and the saved session
  install-desktop            only install the launcher entry
  uninstall-desktop          only delete the launcher entry
  quit                       end the background process
  --help, --version

Exit codes: 0 success, 1 failure, 2 wrong usage, 3 the background process is not running, 4 busy.
</source>
        <translation>用法：pindesk [命令] [选项]

  （不带命令）、background   启动常驻进程（托盘 / 管理窗口）
  capture                    框选屏幕并贴在桌面上（每块显示器各自框选）
      --copy                 贴图的同时复制到剪贴板
      --copy-only            只复制，不贴图
      --include-pins         让已有贴图留在画面里（默认先让开）
  pin &lt;图片文件&gt;...           把图片文件贴到桌面
  paste                      把剪贴板里的图片贴到桌面
  toggle                     隐藏全部贴图 / 恢复刚才隐藏的那些
  undo-close                 找回最近关闭的一张
  manage                     打开贴图管理窗口
  cancel                     取消正在进行的截图
  list [--json]              列出贴图和当前状态
  save &lt;序号|标识&gt; &lt;文件&gt;     把一张贴图按原始像素存成文件（格式看扩展名）
  close &lt;序号|标识|all&gt;       关闭贴图
  doctor [--json]            报告实际使用的取图方式、贴图窗口方式和各显示器
  clear-session              删除本程序保存的会话（不动导出的文件）
  install                    一次装好：启动器条目（KDE 上同时授权逐屏取图）、登录时自动启动，
                             并立即启动常驻进程；常驻进程会向桌面注册全局快捷键
                             （Windows 上默认不注册，在托盘“选项 → 全局热键…”里设置）
      --no-autostart         不设置登录时自动启动
  uninstall                  退出常驻进程，删除上面装的条目、自启动和快捷键绑定
      --purge                同时删除设置和保存的会话
  install-desktop            只安装启动器条目
  uninstall-desktop          只删除启动器条目
  quit                       退出常驻进程
  --help, --version

退出码：0 成功，1 失败，2 用法错误，3 常驻进程没有运行，4 正忙。
</translation>
    </message>
    <message>
        <source>%1 takes no arguments: %2</source>
        <translation>%1 不接受参数：%2</translation>
    </message>
    <message>
        <source>capture: unknown option %1</source>
        <translation>capture 不认识的选项：%1</translation>
    </message>
    <message>
        <source>--copy and --copy-only cannot be used together</source>
        <translation>--copy 和 --copy-only 只能选一个</translation>
    </message>
    <message>
        <source>pin needs at least one image file</source>
        <translation>pin 需要至少一个图片文件</translation>
    </message>
    <message>
        <source>%1: unknown option %2</source>
        <translation>%1 不认识的选项：%2</translation>
    </message>
    <message>
        <source>Usage: save &lt;number|id&gt; &lt;file&gt;</source>
        <translation>用法：save &lt;序号|标识&gt; &lt;文件&gt;</translation>
    </message>
    <message>
        <source>Usage: close &lt;number|id|all&gt;</source>
        <translation>用法：close &lt;序号|标识|all&gt;</translation>
    </message>
    <message>
        <source>install: unknown option %1</source>
        <translation>install 不认识的选项：%1</translation>
    </message>
    <message>
        <source>uninstall: unknown option %1</source>
        <translation>uninstall 不认识的选项：%1</translation>
    </message>
    <message>
        <source>Unknown command: %1</source>
        <translation>不认识的命令：%1</translation>
    </message>
    <message>
        <source>
… and %1 more, see pindesk doctor</source>
        <translation>
……另有 %1 条，见 pindesk doctor</translation>
    </message>
    <message>
        <source>The capture took too long and was cancelled</source>
        <translation>截图超时，已取消</translation>
    </message>
    <message>
        <source>A capture is in progress; finish or cancel it first</source>
        <translation>正在截图，请先完成或取消</translation>
    </message>
    <message>
        <source>Close PinDesk's open dialog first</source>
        <translation>请先关闭 PinDesk 打开着的对话框</translation>
    </message>
    <message>
        <source>%1: %2</source>
        <translation>%1：%2</translation>
    </message>
    <message>
        <source>The screen could not be captured. %1</source>
        <translation>无法取图。%1</translation>
    </message>
    <message>
        <source>; </source>
        <translation>；</translation>
    </message>
    <message>
        <source>There is no screen to select on. %1</source>
        <translation>没有可以框选的屏幕。%1</translation>
    </message>
    <message>
        <source>This time the picture was cut per monitor from the system's picture of the whole desktop. Run pindesk install once, and KDE allows capturing screen by screen in the original resolution.</source>
        <translation>这次是从系统返回的整张桌面图里按显示器切出来的。运行一次 pindesk install，KDE 就会允许逐屏按原始分辨率取图。</translation>
    </message>
    <message>
        <source>There is no such pin</source>
        <translation>没有这张贴图</translation>
    </message>
    <message>
        <source>PNG image (*.png)</source>
        <translation>PNG 图片 (*.png)</translation>
    </message>
    <message>
        <source>JPEG image (*.jpg)</source>
        <translation>JPEG 图片 (*.jpg)</translation>
    </message>
    <message>
        <source>Save as</source>
        <translation>另存为</translation>
    </message>
    <message>
        <source>All files (*)</source>
        <translation>所有文件 (*)</translation>
    </message>
    <message>
        <source>
The pin is still there; you can save it somewhere else.</source>
        <translation>
贴图仍然保留，可以换一个位置再存。</translation>
    </message>
    <message>
        <source>The monitor layout changed; this capture was cancelled</source>
        <translation>显示器的布局变了，这次截图已取消</translation>
    </message>
    <message>
        <source>There is no image on the clipboard</source>
        <translation>剪贴板里没有图片</translation>
    </message>
    <message>
        <source>Cannot read %1: %2</source>
        <translation>无法读取 %1：%2</translation>
    </message>
    <message>
        <source>The saved session has been cleared</source>
        <translation>已清除本程序保存的会话</translation>
    </message>
    <message>
        <source>. </source>
        <translation>。</translation>
    </message>
    <message>
        <source>The session is not saved any more during this run; saving resumes at the next start</source>
        <translation>本次运行不再保存会话，下次启动后照常保存</translation>
    </message>
    <message>
        <source>Delete the session saved by this program?
The pins on the desktop and the files you have exported are not affected.</source>
        <translation>删除本程序保存的会话？
桌面上现有的贴图和你导出过的文件不受影响。</translation>
    </message>
    <message>
        <source>
The session is not saved any more during this run either: after quitting, the pins now on the desktop are not restored. Saving resumes at the next start.</source>
        <translation>
本次运行也不再保存会话：退出后，现在桌面上的贴图不会恢复。下次启动后照常保存。</translation>
    </message>
    <message>
        <source>Some pins have not been saved and are lost after quitting:
%1</source>
        <translation>有贴图没有保存，退出后就找不回来了：
%1</translation>
    </message>
    <message>
        <source>A closed pin could not be removed from the saved session and may come back at the next start:
%1</source>
        <translation>关掉的贴图没能从保存的会话里去掉，下次启动时可能又会出现：
%1</translation>
    </message>
    <message>
        <source>%1

Quit anyway?</source>
        <translation>%1

仍然退出？</translation>
    </message>
    <message>
        <source>Capture and pin</source>
        <translation>截图并贴图</translation>
    </message>
    <message>
        <source>Capture to clipboard</source>
        <translation>截图并复制</translation>
    </message>
    <message>
        <source>Pin the image on the clipboard</source>
        <translation>把剪贴板的图片贴出来</translation>
    </message>
    <message>
        <source>Hide all pins</source>
        <translation>隐藏全部贴图</translation>
    </message>
    <message>
        <source>Undo close</source>
        <translation>撤销关闭</translation>
    </message>
    <message>
        <source>Manage pins…</source>
        <translation>管理贴图…</translation>
    </message>
    <message>
        <source>Options</source>
        <translation>选项</translation>
    </message>
    <message>
        <source>Keep existing pins in the picture when capturing</source>
        <translation>截图时让已有贴图留在画面里</translation>
    </message>
    <message>
        <source>Always place new pins where they were captured</source>
        <translation>新贴图始终原位贴出</translation>
    </message>
    <message>
        <source>Restore unclosed pins at the next start</source>
        <translation>下次启动时恢复未关闭的贴图</translation>
    </message>
    <message>
        <source>Start at login</source>
        <translation>登录时自动启动</translation>
    </message>
    <message>
        <source>Do not save the session during this run</source>
        <translation>本次运行不保存会话</translation>
    </message>
    <message>
        <source>Clear local session…</source>
        <translation>清除本地会话…</translation>
    </message>
    <message>
        <source>Global hotkeys…</source>
        <translation>全局热键…</translation>
    </message>
    <message>
        <source>Quit</source>
        <translation>退出</translation>
    </message>
    <message>
        <source>PinDesk · Screenshot pins</source>
        <translation>PinDesk · 截图贴图</translation>
    </message>
    <message>
        <source>This desktop has no tray; open the management window with pindesk manage</source>
        <translation>这个桌面没有托盘，用 pindesk manage 打开管理窗口</translation>
    </message>
    <message>
        <source>Show the pins that were just hidden</source>
        <translation>显示刚才隐藏的贴图</translation>
    </message>
    <message>
        <source>Capture: %1 · Pin windows: %2</source>
        <translation>取图：%1 · 贴图窗口：%2</translation>
    </message>
    <message>
        <source> (not used yet)</source>
        <translation>（尚未使用）</translation>
    </message>
    <message>
        <source>
Shortcuts: %1</source>
        <translation>
快捷键：%1</translation>
    </message>
    <message>
        <source>
Session: %1</source>
        <translation>
会话：%1</translation>
    </message>
    <message>
        <source>Choose images</source>
        <translation>选择图片</translation>
    </message>
    <message>
        <source>Images (*.png *.jpg *.jpeg *.bmp *.webp *.gif);;All files (*)</source>
        <translation>图片 (*.png *.jpg *.jpeg *.bmp *.webp *.gif);;所有文件 (*)</translation>
    </message>
    <message>
        <source>%1 is already bound to “%2” in this program</source>
        <translation>%1 已在本程序中绑定给“%2”</translation>
    </message>
    <message>
        <source>No global shortcuts registered: %1</source>
        <translation>没有注册全局快捷键：%1</translation>
    </message>
    <message>
        <source>PinDesk · Global hotkeys</source>
        <translation>PinDesk · 全局热键</translation>
    </message>
    <message>
        <source>Leave a field empty for no hotkey. Changes take effect when saved. The keys can also be edited in the registry under %1\hotkeys.</source>
        <translation>留空表示不启用该热键。保存后立即生效，也可以在注册表 %1\hotkeys 中编辑。</translation>
    </message>
    <message>
        <source>%1 is used twice: “%2” keeps it, and the other field was cleared</source>
        <translation>检测到重复按键 %1，已保留“%2”并清空重复项</translation>
    </message>
    <message>
        <source>Clear</source>
        <translation>清除</translation>
    </message>
    <message>
        <source>%1:</source>
        <translation>%1：</translation>
    </message>
    <message>
        <source>%1 was moved from “%2” to “%3” (“Cancel” undoes this)</source>
        <translation>已将 %1 从“%2”改绑到“%3”（点“取消”可还原）</translation>
    </message>
    <message>
        <source>, </source>
        <translation>、</translation>
    </message>
    <message>
        <source>Save</source>
        <translation>保存</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation>取消</translation>
    </message>
    <message>
        <source>Use recommended keys</source>
        <translation>填入推荐键</translation>
    </message>
    <message>
        <source>Switched off in the settings (shortcuts/enabled=false). </source>
        <translation>已在设置里关闭（shortcuts/enabled=false）。</translation>
    </message>
    <message>
        <source>The background process registers them with the desktop when it starts; this answer does not come from it</source>
        <translation>常驻进程启动时向桌面注册；现在应答的不是常驻进程</translation>
    </message>
    <message>
        <source>Registering with the desktop…</source>
        <translation>正在向桌面注册…</translation>
    </message>
    <message>
        <source>Not registered (%1). Commands can still be bound in the desktop's shortcut settings</source>
        <translation>没有注册（%1）。仍可在桌面的快捷键设置里绑定命令行</translation>
    </message>
    <message>
        <source>Registered with the desktop; change the keys in its shortcut settings</source>
        <translation>已向桌面注册，在桌面的快捷键设置里改键</translation>
    </message>
    <message>
        <source>
  No key yet: </source>
        <translation>
  还没有按键：</translation>
    </message>
    <message>
        <source>pindesk is already running</source>
        <translation>pindesk 已在运行</translation>
    </message>
    <message>
        <source>Pinned: %1</source>
        <translation>已贴出 %1 张</translation>
    </message>
    <message>
        <source>The image on the clipboard has been pinned</source>
        <translation>已贴出剪贴板里的图片</translation>
    </message>
    <message>
        <source>The management window is open: the clipboard is read when it gets the focus</source>
        <translation>已打开管理窗口：在它获得焦点后会读取剪贴板</translation>
    </message>
    <message>
        <source>No pins</source>
        <translation>没有贴图</translation>
    </message>
    <message>
        <source>All pins are hidden</source>
        <translation>已隐藏全部贴图</translation>
    </message>
    <message>
        <source>The hidden pins are back</source>
        <translation>已恢复隐藏的贴图</translation>
    </message>
    <message>
        <source>The last closed pin is back</source>
        <translation>已找回最近关闭的一张</translation>
    </message>
    <message>
        <source>There is no closed pin to reopen</source>
        <translation>没有可以找回的贴图</translation>
    </message>
    <message>
        <source>No capture is in progress</source>
        <translation>没有正在进行的截图</translation>
    </message>
    <message>
        <source>Cancelled</source>
        <translation>已取消</translation>
    </message>
    <message>
        <source>Quitting</source>
        <translation>正在退出</translation>
    </message>
    <message>
        <source>%1  %2×%3 pixels  %4 (%5,%6)  %7%8</source>
        <translation>%1  %2×%3 像素  %4 (%5,%6)  %7%8</translation>
    </message>
    <message>
        <source>hidden</source>
        <translation>已隐藏</translation>
    </message>
    <message>
        <source>shown</source>
        <translation>显示中</translation>
    </message>
    <message>
        <source>  folded</source>
        <translation>  已收起</translation>
    </message>
    <message>
        <source>There is no such pin: %1</source>
        <translation>没有这张贴图：%1</translation>
    </message>
    <message>
        <source>The background process cannot carry out this command</source>
        <translation>这个命令不能交给常驻进程执行</translation>
    </message>
    <message>
        <source>pindesk %1 (Qt %2)</source>
        <translation>pindesk %1（Qt %2）</translation>
    </message>
    <message>
        <source>Desktop: %1, Qt platform plugin %2</source>
        <translation>桌面：%1，Qt 平台插件 %2</translation>
    </message>
    <message>
        <source>unknown</source>
        <translation>未知</translation>
    </message>
    <message>
        <source>Monitors:</source>
        <translation>显示器：</translation>
    </message>
    <message>
        <source>  %1  at %2,%3  logical size %4×%5  scale %6%7%8</source>
        <translation>  %1  位置 %2,%3  逻辑尺寸 %4×%5  缩放 %6%7%8</translation>
    </message>
    <message>
        <source> (rounded by Qt; the exact value is shown after a capture)</source>
        <translation>（Qt 取整后的值，截一次图后这里显示实际值）</translation>
    </message>
    <message>
        <source>  primary</source>
        <translation>  主屏</translation>
    </message>
    <message>
        <source>Capture methods (tried in this order): %1</source>
        <translation>取图方式（按顺序尝试）：%1</translation>
    </message>
    <message>
        <source>Last method used: %1</source>
        <translation>上一次实际使用：%1</translation>
    </message>
    <message>
        <source>no capture yet</source>
        <translation>尚未截图</translation>
    </message>
    <message>
        <source>KWin capture screen by screen: not allowed (run pindesk install once)</source>
        <translation>KWin 逐屏取图：未授权（运行一次 pindesk install）</translation>
    </message>
    <message>
        <source>KWin capture screen by screen: allowed</source>
        <translation>KWin 逐屏取图：已授权</translation>
    </message>
    <message>
        <source>Pin windows: %1</source>
        <translation>贴图窗口：%1</translation>
    </message>
    <message>
        <source>yes</source>
        <translation>是</translation>
    </message>
    <message>
        <source>no (the KWin rule has to be imported)</source>
        <translation>否（需要导入 KWin 规则）</translation>
    </message>
    <message>
        <source>no (switch it on in the window menu, for example with Alt+Space)</source>
        <translation>否（可在窗口菜单如 Alt+Space 里开启置顶）</translation>
    </message>
    <message>
        <source>  Can be positioned: %1; on top without configuration: %2</source>
        <translation>  可以按坐标放置：%1；无需配置即置顶：%2</translation>
    </message>
    <message>
        <source>no</source>
        <translation>否</translation>
    </message>
    <message>
        <source>Tray: %1</source>
        <translation>托盘：%1</translation>
    </message>
    <message>
        <source>available</source>
        <translation>有</translation>
    </message>
    <message>
        <source>none (open the management window with the manage command)</source>
        <translation>没有（用 manage 命令打开管理窗口）</translation>
    </message>
    <message>
        <source>Shortcuts: %1</source>
        <translation>快捷键：%1</translation>
    </message>
    <message>
        <source>Launcher entry: %1</source>
        <translation>启动器条目：%1</translation>
    </message>
    <message>
        <source>none (run pindesk install)</source>
        <translation>没有（运行 pindesk install）</translation>
    </message>
    <message>
        <source>Start at login: %1</source>
        <translation>登录时自动启动：%1</translation>
    </message>
    <message>
        <source>Restore unclosed pins: %1 (%2)</source>
        <translation>恢复未关闭的贴图：%1（%2）</translation>
    </message>
    <message>
        <source>off</source>
        <translation>关</translation>
    </message>
    <message>
        <source>on, but not saved during this run</source>
        <translation>开，但本次运行不保存</translation>
    </message>
    <message>
        <source>on</source>
        <translation>开</translation>
    </message>
    <message>
        <source>Note: %1</source>
        <translation>注意：%1</translation>
    </message>
    <message>
        <source>The command line program and the background process are different versions; quit the old background process first</source>
        <translation>命令行程序和常驻进程的版本不一致，请先退出旧的常驻进程</translation>
    </message>
    <message>
        <source>error code %1</source>
        <translation>错误码 %1</translation>
    </message>
    <message>
        <source>Launcher entry installed: %1</source>
        <translation>已安装启动器条目：%1</translation>
    </message>
    <message>
        <source>Start at login: existing setting kept (%1)</source>
        <translation>登录时自动启动：保持已有设置（%1）</translation>
    </message>
    <message>
        <source>The background process is already running; it reads the permissions and shortcuts again</source>
        <translation>常驻进程已在运行，已让它重新读取授权和快捷键</translation>
    </message>
    <message>
        <source>Cannot start the background process: %1</source>
        <translation>无法启动常驻进程：%1</translation>
    </message>
    <message>
        <source>The background process does not answer; run pindesk directly to see why</source>
        <translation>常驻进程没有应答，请直接运行 pindesk 查看原因</translation>
    </message>
    <message>
        <source>Background process started (with an icon in the tray)</source>
        <translation>已启动常驻进程（托盘里有图标）</translation>
    </message>
    <message>
        <source>Background process started (no tray icon; open the management window with pindesk manage)</source>
        <translation>已启动常驻进程（没有托盘图标，用 pindesk manage 打开管理窗口）</translation>
    </message>
    <message>
        <source>This is the first registration: KDE opens its shortcut settings once, where you can change the keys</source>
        <translation>这是第一次注册：KDE 会打开一次快捷键设置页，可以在那里直接改键</translation>
    </message>
    <message>
        <source>If the desktop shows a window to confirm the global shortcuts, they work after you confirm them there</source>
        <translation>如果桌面弹出了全局快捷键确认窗口，在里面确认后即可生效</translation>
    </message>
    <message>
        <source>To uninstall: pindesk uninstall</source>
        <translation>卸载：pindesk uninstall</translation>
    </message>
    <message>
        <source>The settings and the saved session were not deleted: %1</source>
        <translation>没有删除设置和保存的会话：%1</translation>
    </message>
    <message>
        <source>Cannot look at %1; check its permissions and those of the folder above it</source>
        <translation>无法查看 %1，请检查它和上级目录的权限</translation>
    </message>
    <message>
        <source>Saved session deleted: %1</source>
        <translation>已删除保存的会话：%1</translation>
    </message>
    <message>
        <source>The saved session was not deleted completely. %1</source>
        <translation>保存的会话没有删干净，%1</translation>
    </message>
    <message>
        <source>Settings deleted: %1</source>
        <translation>已删除设置：%1</translation>
    </message>
    <message>
        <source>%1 contains other files and was not touched</source>
        <translation>%1 里还有别的文件，没有动</translation>
    </message>
    <message>
        <source>The background process has ended</source>
        <translation>已退出常驻进程</translation>
    </message>
    <message>
        <source>The background process did not end</source>
        <translation>常驻进程没有退出</translation>
    </message>
    <message>
        <source>The settings and the saved session were not touched (uninstall --purge deletes them too)</source>
        <translation>设置和保存的会话没有动（uninstall --purge 会一并删除）</translation>
    </message>
    <message>
        <source>Another pindesk is starting but does not answer</source>
        <translation>另一个 pindesk 正在启动，但没有应答</translation>
    </message>
    <message>
        <source>pindesk is not running</source>
        <translation>pindesk 没有在运行</translation>
    </message>
    <message>
        <source>Cannot create the lock file %1; check the permissions of its folder</source>
        <translation>无法创建锁文件 %1，请检查它所在目录的权限</translation>
    </message>
    <message>
        <source>Cannot set up communication between processes: %1</source>
        <translation>无法建立进程间通信：%1</translation>
    </message>
    <message>
        <source>no image or no screen</source>
        <translation>没有图像或没有屏幕</translation>
    </message>
    <message>
        <source>the geometry of screen %1 is invalid</source>
        <translation>屏幕 %1 的几何信息无效</translation>
    </message>
    <message>
        <source>the proportions of the picture, %1×%2, differ from those of the screen layout, %3×%4</source>
        <translation>整图 %1×%2 与屏幕布局 %3×%4 的比例不一致</translation>
    </message>
    <message>
        <source>the picture, %1×%2, fits %3 screens, and it is not certain which one it shows</source>
        <translation>整图 %1×%2 同时符合 %3 块屏幕，无法确定属于哪一块</translation>
    </message>
    <message>
        <source>Show or hide all pins</source>
        <translation>显示或隐藏全部贴图</translation>
    </message>
    <message>
        <source>Capture to clipboard (no pin)</source>
        <translation>截图并复制（不贴图）</translation>
    </message>
    <message>
        <source>Reopen the last closed pin</source>
        <translation>找回最近关闭的贴图</translation>
    </message>
    <message>
        <source>Open the management window</source>
        <translation>打开贴图管理窗口</translation>
    </message>
    <message>
        <source>No valid key</source>
        <translation>没有有效的按键</translation>
    </message>
    <message>
        <source>A global hotkey has to be a single key combination</source>
        <translation>全局热键只能是一次按下的组合</translation>
    </message>
    <message>
        <source>%1 needs Ctrl, Alt or Win; otherwise it would stop working in other programs</source>
        <translation>%1 要加上 Ctrl、Alt 或 Win 键，否则它在别的程序里就不能用了</translation>
    </message>
    <message>
        <source>%1 not registered (%2)</source>
        <translation>%1 没有注册（%2）</translation>
    </message>
    <message>
        <source>Global hotkeys: </source>
        <translation>全局热键：</translation>
    </message>
    <message>
        <source>Cannot create the folder %1</source>
        <translation>无法创建目录 %1</translation>
    </message>
    <message>
        <source>Cannot write %1: %2</source>
        <translation>无法写入 %1：%2</translation>
    </message>
    <message>
        <source>Written: %1
It starts %2
On KDE, KWin captures screen by screen from the next capture on.</source>
        <translation>已写入 %1
指向 %2
KDE 上从下一次截图起改用 KWin 逐屏原生取图。</translation>
    </message>
    <message>
        <source>Written: %1
It starts %2
The desktop can now recognise this program by the entry and register its global shortcuts.</source>
        <translation>已写入 %1
指向 %2
桌面现在可按此条目识别本程序并登记全局快捷键。</translation>
    </message>
    <message>
        <source>Cannot delete %1</source>
        <translation>无法删除 %1</translation>
    </message>
    <message>
        <source>Deleted: %1</source>
        <translation>已删除 %1</translation>
    </message>
    <message>
        <source>No launcher entry was installed</source>
        <translation>没有安装过启动器条目</translation>
    </message>
    <message>
        <source>No longer starts at login (deleted %1)</source>
        <translation>已取消登录时自动启动（删除 %1）</translation>
    </message>
    <message>
        <source>Starts at login (%1)</source>
        <translation>已设置登录时自动启动（%1）</translation>
    </message>
    <message>
        <source>Please delete the shortcut bindings in this desktop's own settings</source>
        <translation>这个桌面的快捷键绑定请在它自己的设置里删除</translation>
    </message>
    <message>
        <source>The desktop still keeps this program's shortcut bindings; delete them in System Settings → Keyboard → Shortcuts</source>
        <translation>桌面仍保留着本程序的快捷键绑定，可在 系统设置 → 键盘 → 快捷键 里删除</translation>
    </message>
    <message>
        <source>The shortcut bindings the desktop kept for this program have been deleted</source>
        <translation>已删除桌面为本程序保存的快捷键绑定</translation>
    </message>
    <message>
        <source>The desktop kept no shortcut bindings for this program</source>
        <translation>桌面没有为本程序保存快捷键绑定</translation>
    </message>
    <message>
        <source>Cannot create a buffer for the picture</source>
        <translation>无法创建接收缓冲</translation>
    </message>
    <message>
        <source>KWin returned an image description that cannot be understood</source>
        <translation>KWin 返回了无法识别的图像描述</translation>
    </message>
    <message>
        <source>KWin returned the unknown pixel format %1</source>
        <translation>KWin 返回了未知的像素格式 %1</translation>
    </message>
    <message>
        <source>Cannot allocate memory for a picture of %1×%2</source>
        <translation>无法为 %1×%2 的画面分配内存</translation>
    </message>
    <message>
        <source>Cannot read the picture data</source>
        <translation>无法读取画面数据</translation>
    </message>
    <message>
        <source>The picture data is incomplete (received %1 of %2 bytes)</source>
        <translation>画面数据不完整（收到 %1 / %2 字节）</translation>
    </message>
    <message>
        <source>Screen %1 could not be captured: %2</source>
        <translation>屏幕 %1 无法取图：%2</translation>
    </message>
    <message>
        <source>KWin has not allowed this program to capture directly</source>
        <translation>KWin 没有授权本程序直接取图</translation>
    </message>
    <message>
        <source>No screen could be captured</source>
        <translation>没有任何屏幕可以取图</translation>
    </message>
    <message>
        <source>KWin, screen by screen</source>
        <translation>KWin 逐屏原生取图</translation>
    </message>
    <message>
        <source>%1 was not found</source>
        <translation>没有找到 %1</translation>
    </message>
    <message>
        <source>the interface version of %1 does not match</source>
        <translation>%1 的接口版本不匹配</translation>
    </message>
    <message>
        <source>the window cannot become a layer window</source>
        <translation>窗口不能成为层窗口</translation>
    </message>
    <message>
        <source>A pin could not become a layer window: the desktop decides where it is, and other windows may cover it</source>
        <translation>有贴图没能成为层窗口：它的位置由桌面安排，也可能被别的窗口盖住</translation>
    </message>
    <message>
        <source>The management window could not become a layer window: pins may cover it</source>
        <translation>管理窗口没能成为层窗口：它可能被贴图盖住</translation>
    </message>
    <message>
        <source>The selection window could not become a layer window; an ordinary full-screen window is used this time</source>
        <translation>选区窗口没能成为层窗口，这次改用普通的全屏窗口</translation>
    </message>
    <message>
        <source>KDE layer windows (LayerShellQt, one per pin)</source>
        <translation>KDE 层窗口（LayerShellQt，每张贴图一个）</translation>
    </message>
    <message>
        <source>There is no session bus</source>
        <translation>没有会话总线</translation>
    </message>
    <message>
        <source>The desktop did not answer in time</source>
        <translation>等待桌面应答超时</translation>
    </message>
    <message>
        <source>The first capture needs your permission</source>
        <translation>首次截图需要系统授权</translation>
    </message>
    <message>
        <source>Click this window to be asked for it (Esc cancels)</source>
        <translation>请点一下本窗口以弹出授权框（Esc 取消）</translation>
    </message>
    <message>
        <source>The system's screenshot did not arrive in time</source>
        <translation>等待系统截图超时</translation>
    </message>
    <message>
        <source>There is no session bus, so the system's screenshot cannot be used</source>
        <translation>没有会话总线，无法使用系统截图</translation>
    </message>
    <message>
        <source>The system's screenshot interface is not available: %1</source>
        <translation>系统截图接口不可用：%1</translation>
    </message>
    <message>
        <source>Asking for the permission to capture was cancelled</source>
        <translation>已取消系统截图授权</translation>
    </message>
    <message>
        <source>The system's screenshot was cancelled or refused</source>
        <translation>系统截图被取消或被拒绝</translation>
    </message>
    <message>
        <source>The desktop has not allowed direct captures; its own screenshot window is used instead</source>
        <translation>桌面未授权直接取图，改用系统自带的截图窗口</translation>
    </message>
    <message>
        <source>The desktop is still indexing the new launcher entry; its own screenshot window is used this time</source>
        <translation>桌面还在读取刚安装的启动器条目，这次先用系统自带的截图窗口</translation>
    </message>
    <message>
        <source>Captures were not allowed in the system's window (this can be changed in Settings → Apps → PinDesk)</source>
        <translation>没有在系统授权窗口里允许截图（以后可在系统设置 → 应用 → PinDesk 里开启）</translation>
    </message>
    <message>
        <source>The system's screenshot failed (code %1)</source>
        <translation>系统截图失败（代码 %1）</translation>
    </message>
    <message>
        <source>The system's screenshot did not return a local file</source>
        <translation>系统截图没有返回本地文件</translation>
    </message>
    <message>
        <source>The result of the system's screenshot cannot be decoded: %1 (file %2)</source>
        <translation>系统截图的结果无法解码：%1（文件 %2）</translation>
    </message>
    <message>
        <source>It is not certain that the picture %1 returned by the system was made for this capture; it was not deleted</source>
        <translation>系统截图返回的图片 %1 不能确认是这次产生的，没有删除</translation>
    </message>
    <message>
        <source>The picture of the desktop left by the system could not be deleted: %1 (%2)</source>
        <translation>系统截图留下的桌面图片没能删除：%1（%2）</translation>
    </message>
    <message>
        <source>The system's picture cannot be matched to the monitors (%1); the system's own selection is used instead</source>
        <translation>无法把系统返回的整图对应到各显示器（%1），改用系统自带的选择</translation>
    </message>
    <message>
        <source>The compositor has scaled the picture of screen %1 (%2 times in the picture, which differs from the screen's own scale)</source>
        <translation>屏幕 %1 的画面由合成器缩放过（图中 %2 倍，与屏幕自身的缩放不同）</translation>
    </message>
    <message>
        <source>The system only returned the picture of screen %1</source>
        <translation>系统只返回了屏幕 %1 的画面</translation>
    </message>
    <message>
        <source>Portal, cut per screen</source>
        <translation>Portal 整图按屏切分</translation>
    </message>
    <message>
        <source>the portal of this desktop does not recognise programs started from a terminal; start it from the launcher or at login</source>
        <translation>这个桌面的门户服务认不出从终端启动的程序，请从启动器启动或设为登录时自动启动</translation>
    </message>
    <message>
        <source>this desktop has no xdg-desktop-portal service</source>
        <translation>这个桌面没有 xdg-desktop-portal 服务</translation>
    </message>
    <message>
        <source>the desktop does not know this program (%1). Run pindesk install to install the launcher entry</source>
        <translation>桌面不认识本程序（%1）。运行 pindesk install 安装启动器条目后即可</translation>
    </message>
    <message>
        <source>no launcher entry</source>
        <translation>没有启动器条目</translation>
    </message>
    <message>
        <source>the portal of this desktop offers no global shortcuts (%1)</source>
        <translation>这个桌面的门户不提供全局快捷键（%1）</translation>
    </message>
    <message>
        <source>the desktop refused the session for global shortcuts</source>
        <translation>桌面拒绝了全局快捷键会话</translation>
    </message>
    <message>
        <source>the desktop did not return a session for global shortcuts</source>
        <translation>桌面没有返回全局快捷键会话</translation>
    </message>
    <message>
        <source>registering the shortcuts with the desktop failed (%1)</source>
        <translation>向桌面注册快捷键失败（%1）</translation>
    </message>
    <message>
        <source>the shortcuts were not confirmed in the desktop's window</source>
        <translation>没有在桌面的确认窗口里同意注册快捷键</translation>
    </message>
    <message>
        <source>This desktop has no layer-shell protocol; pins are ordinary windows</source>
        <translation>这个桌面没有 layer-shell 协议，贴图使用普通窗口</translation>
    </message>
    <message>
        <source>Layer windows are not available (%1); pins are ordinary windows</source>
        <translation>层窗口不可用（%1），贴图使用普通窗口</translation>
    </message>
    <message>
        <source>KWin is not on the session bus; capturing through KWin is not possible</source>
        <translation>会话总线上没有 KWin，无法使用 KWin 取图</translation>
    </message>
    <message>
        <source>Starting at login is not implemented on this system</source>
        <translation>这个系统上还没有实现登录时自动启动</translation>
    </message>
    <message>
        <source>A launcher entry cannot be installed on this system</source>
        <translation>这个系统上不能安装启动器条目</translation>
    </message>
    <message>
        <source>Bind commands in the desktop's shortcut settings (this program takes no global keys itself)</source>
        <translation>由桌面的快捷键设置调用命令行（本程序自己不占用全局键）</translation>
    </message>
    <message>
        <source>Cannot change the folder %1; check its permissions</source>
        <translation>不能改动目录 %1，请检查它的权限</translation>
    </message>
    <message>
        <source>The settings could not be deleted: %1</source>
        <translation>没能删除设置：%1</translation>
    </message>
    <message>
        <source>Screen %1 could not be captured</source>
        <translation>屏幕 %1 无法取图</translation>
    </message>
    <message>
        <source>Qt, screen by screen</source>
        <translation>Qt 逐屏抓取</translation>
    </message>
    <message>
        <source>Ordinary windows kept on top</source>
        <translation>普通置顶窗口</translation>
    </message>
    <message>
        <source>Ordinary windows (Wayland: placed by the desktop; staying on top needs the KWin rule)</source>
        <translation>普通窗口（Wayland：位置由桌面安排，置顶需要 KWin 规则）</translation>
    </message>
    <message>
        <source>Ordinary windows (Wayland: placed by the desktop; staying on top is switched on in the window menu)</source>
        <translation>普通窗口（Wayland：位置由桌面安排，置顶需在窗口菜单里开启）</translation>
    </message>
    <message>
        <source>Unsupported key combination: %1</source>
        <translation>不支持的按键组合：%1</translation>
    </message>
    <message>
        <source>%1 is taken by another program; choose another key</source>
        <translation>%1 已被其他程序占用，请换一个按键</translation>
    </message>
    <message>
        <source>No global hotkeys (set them under “Options → Global hotkeys…” in the tray menu or in the registry under %1\hotkeys)</source>
        <translation>未启用全局热键（可在托盘“选项 → 全局热键…”或注册表 %1\hotkeys 中设置）</translation>
    </message>
    <message>
        <source>Configured global hotkeys: %1 (registered when the background process starts; this answer does not come from it)</source>
        <translation>已配置的全局热键：%1（常驻进程启动时注册；现在应答的不是常驻进程）</translation>
    </message>
    <message>
        <source>Cannot find the Start menu folder</source>
        <translation>无法确定开始菜单目录</translation>
    </message>
    <message>
        <source>Cannot replace the existing shortcut %1</source>
        <translation>无法替换已有快捷方式 %1</translation>
    </message>
    <message>
        <source>Cannot create the shortcut %1</source>
        <translation>无法创建快捷方式 %1</translation>
    </message>
    <message>
        <source>Written: %1
It starts %2</source>
        <translation>已写入 %1
指向 %2</translation>
    </message>
    <message>
        <source>Cannot open the registry key for starting at login: %1</source>
        <translation>无法打开自启动注册表项：%1</translation>
    </message>
    <message>
        <source>Cannot switch off starting at login: %1</source>
        <translation>无法删除登录时自动启动：%1</translation>
    </message>
    <message>
        <source>No longer starts at login (%1)</source>
        <translation>已取消登录时自动启动（%1）</translation>
    </message>
    <message>
        <source>Cannot write to the registry key for starting at login: %1</source>
        <translation>无法写入自启动注册表项：%1</translation>
    </message>
    <message>
        <source>Cannot switch on starting at login: %1</source>
        <translation>无法写入登录时自动启动：%1</translation>
    </message>
    <message>
        <source>Cannot read or delete %1: %2</source>
        <translation>不能读取或删除 %1：%2</translation>
    </message>
    <message>
        <source>The settings could not be deleted: %1 (%2)</source>
        <translation>没能删除设置：%1（%2）</translation>
    </message>
    <message>
        <source>The image is too large (%1×%2 pixels): decoding it needs more than %3 MB of memory</source>
        <translation>图片太大（%1×%2 像素），解码需要的内存超过 %3 MB</translation>
    </message>
    <message>
        <source>Cannot save to %1: %2</source>
        <translation>无法保存到 %1：%2</translation>
    </message>
    <message>
        <source>Unsupported image format .%1</source>
        <translation>不支持的图片格式 .%1</translation>
    </message>
    <message>
        <source>Cannot create the session folder %1</source>
        <translation>无法创建会话目录 %1</translation>
    </message>
    <message>
        <source>The session folder %1 is not writable; pins only stay in memory</source>
        <translation>会话目录 %1 不能写入，贴图只留在内存里</translation>
    </message>
    <message>
        <source>Another PinDesk (process %1) is using the session folder %2; until it ends, the pins here only stay in memory</source>
        <translation>另一个 PinDesk（进程 %1）正在使用会话目录 %2，它退出之前这里的贴图只留在内存里</translation>
    </message>
    <message>
        <source>Cannot read the session index (%1)</source>
        <translation>无法读取会话索引（%1）</translation>
    </message>
    <message>
        <source>The session index is damaged (%1)</source>
        <translation>会话索引损坏（%1）</translation>
    </message>
    <message>
        <source>The session data has version %1; this program only knows version %2</source>
        <translation>会话数据的版本是 %1，本程序只认识版本 %2</translation>
    </message>
    <message>
        <source>The session index is damaged (the list of pins is missing)</source>
        <translation>会话索引损坏（缺少贴图列表）</translation>
    </message>
    <message>
        <source>%1. The existing files stay in %2, and the session is not saved during this run; when they are no longer needed, delete them with “Clear local session”</source>
        <translation>%1。原有文件保留在 %2，本次运行不保存会话；不再需要它们时用“清除本地会话”删除</translation>
    </message>
    <message>
        <source>The session index is gone. Images in %1 that were not restored and stay as they are: %2</source>
        <translation>会话索引不见了，%1 里的 %2 张图片没有恢复，已原样保留</translation>
    </message>
    <message>
        <source>An entry without a valid identifier was skipped</source>
        <translation>跳过一个没有有效标识的条目</translation>
    </message>
    <message>
        <source>A pin was not restored: %1 cannot be read; its record stays and is tried again at the next start</source>
        <translation>一张贴图没有恢复：读不出 %1，记录已保留，下次启动再试</translation>
    </message>
    <message>
        <source>A pin was not restored: the image %1 is gone</source>
        <translation>一张贴图没有恢复：图片 %1 不见了</translation>
    </message>
    <message>
        <source>The record of a pin has wrong values (%1), which were replaced by defaults: %2</source>
        <translation>一张贴图的记录有误（%1），这几项已改用默认值：%2</translation>
    </message>
    <message>
        <source>Cannot create the session folder %1; pins only stay in memory</source>
        <translation>无法创建会话目录 %1，贴图只留在内存里</translation>
    </message>
    <message>
        <source>Cannot write the session index (%1); the latest changes only stay in memory</source>
        <translation>无法写入会话索引（%1），最近的改动只留在内存里</translation>
    </message>
    <message>
        <source>Pins that could not be written to %2 and only stay in memory: %1</source>
        <translation>有 %1 张贴图没能写入 %2，只留在内存里</translation>
    </message>
    <message>
        <source>Images of closed pins that could not be deleted from %2: %1</source>
        <translation>有 %1 张已关闭贴图的图片没能从 %2 删除</translation>
    </message>
    <message>
        <source>Nothing was cleared. %1</source>
        <translation>没有清除。%1</translation>
    </message>
    <message>
        <source>Nothing was cleared: cannot look at %1 (%2); the images in it are still there</source>
        <translation>没有清除：无法查看 %1（%2），里面的图片还在</translation>
    </message>
    <message>
        <source>Files that could not be deleted: %1
%2</source>
        <translation>有 %1 个文件没能删除：
%2</translation>
    </message>
    <message>
        <source>
… all in %1</source>
        <translation>
……都在 %1 里</translation>
    </message>
    <message>
        <source>Nothing was cleared: </source>
        <translation>没有清除：</translation>
    </message>
    <message>
        <source>Drag to resize</source>
        <translation>拖动调整大小</translation>
    </message>
    <message>
        <source>PinDesk · Manage pins</source>
        <translation>PinDesk · 贴图管理</translation>
    </message>
    <message>
        <source>Close this window (Esc); the pins are not affected</source>
        <translation>关闭这个窗口（Esc），贴图不受影响</translation>
    </message>
    <message>
        <source>Paste as pin</source>
        <translation>粘贴为贴图</translation>
    </message>
    <message>
        <source>Pin from file…</source>
        <translation>从文件贴图…</translation>
    </message>
    <message>
        <source>Copy</source>
        <translation>复制</translation>
    </message>
    <message>
        <source>Save as…</source>
        <translation>另存为…</translation>
    </message>
    <message>
        <source>Close this pin</source>
        <translation>关闭这张</translation>
    </message>
    <message>
        <source>Clear local session</source>
        <translation>清除本地会话</translation>
    </message>
    <message>
        <source>This desktop only gives the clipboard to the window with the focus: click this window, or press Ctrl+V here.</source>
        <translation>这个桌面只把剪贴板交给有焦点的窗口：点一下本窗口，或在这里按 Ctrl+V。</translation>
    </message>
    <message>
        <source>Show all</source>
        <translation>显示全部</translation>
    </message>
    <message>
        <source>Hide all</source>
        <translation>隐藏全部</translation>
    </message>
    <message>
        <source> · hidden</source>
        <translation> · 已隐藏</translation>
    </message>
    <message>
        <source>Copy	Ctrl+C</source>
        <translation>复制	Ctrl+C</translation>
    </message>
    <message>
        <source>Copy and close</source>
        <translation>复制并关闭</translation>
    </message>
    <message>
        <source>Save as…	Ctrl+S</source>
        <translation>另存为…	Ctrl+S</translation>
    </message>
    <message>
        <source>Unfold	Double click</source>
        <translation>展开	双击</translation>
    </message>
    <message>
        <source>Fold around this point	Double click</source>
        <translation>收起到这一处	双击</translation>
    </message>
    <message>
        <source>Draw boxes…	B</source>
        <translation>画框标注…	B</translation>
    </message>
    <message>
        <source>Crop…	T</source>
        <translation>裁剪…	T</translation>
    </message>
    <message>
        <source>Turn clockwise	R</source>
        <translation>顺时针旋转 90°	R</translation>
    </message>
    <message>
        <source>Flip horizontally	Alt+H</source>
        <translation>水平翻转	Alt+H</translation>
    </message>
    <message>
        <source>Flip vertically	Alt+V</source>
        <translation>垂直翻转	Alt+V</translation>
    </message>
    <message>
        <source>Restore the whole original picture</source>
        <translation>恢复原图</translation>
    </message>
    <message>
        <source>Original size	Ctrl+0</source>
        <translation>还原大小	Ctrl+0</translation>
    </message>
    <message>
        <source>Opacity</source>
        <translation>透明度</translation>
    </message>
    <message>
        <source>Move aside</source>
        <translation>移到旁边</translation>
    </message>
    <message>
        <source>Move to monitor</source>
        <translation>移到显示器</translation>
    </message>
    <message>
        <source>Close	Esc</source>
        <translation>关闭	Esc</translation>
    </message>
    <message>
        <source>Pin  Enter</source>
        <translation>贴图  Enter</translation>
    </message>
    <message>
        <source>Copy  Ctrl+C</source>
        <translation>复制  Ctrl+C</translation>
    </message>
    <message>
        <source>Cancel  Esc</source>
        <translation>取消  Esc</translation>
    </message>
    <message>
        <source>Drag to draw a box  ·  Enter keeps  ·  Esc discards</source>
        <translation>拖动画框  ·  Enter 完成  ·  Esc 放弃</translation>
    </message>
    <message>
        <source>%1 × %2 pixels</source>
        <translation>%1 × %2 像素</translation>
    </message>
    <message>
        <source>Drag to select, let go to pin  ·  hold Shift while letting go to adjust  ·  Esc or right click cancels</source>
        <translation>拖动框选，松手即贴图  ·  按住 Shift 松手可微调  ·  Esc 或右键取消</translation>
    </message>
    <message>
        <source>Screen %1 disappeared after the capture and was skipped</source>
        <translation>屏幕 %1 在取图后不见了，已跳过</translation>
    </message>
    <message>
        <source>There is no picture of screen %1; nothing can be selected there</source>
        <translation>屏幕 %1 没有取到图，这块屏上不能框选</translation>
    </message>
    <message>
        <source>Screenshot pins</source>
        <translation>截图贴图</translation>
    </message>
    <message>
        <source>Capture a region and keep it on the desktop</source>
        <translation>截一块屏幕并贴在桌面上</translation>
    </message>
    <message>
        <source>Manage pins</source>
        <translation>管理贴图</translation>
    </message>
    <message>
        <source>%1 could not be registered (error code %2)</source>
        <translation>%1 没能注册（错误码 %2）</translation>
    </message>
    <message>
        <source>%1 itself stays; move it to the Trash if you do not need it any more</source>
        <translation>%1 本身没有删除；不再需要的话，把它移到废纸篓</translation>
    </message>
    <message>
        <source>%1 needs ⌘, ⌥ or ⌃; otherwise it would stop working in other programs</source>
        <translation>%1 需要加上 ⌘、⌥ 或 ⌃，否则它在别的程序里就不能用了</translation>
    </message>
    <message>
        <source>Leave a field empty for no hotkey. Changes take effect when saved.</source>
        <translation>留空表示不设热键。保存后立即生效。</translation>
    </message>
    <message>
        <source>Move PinDesk.app to the Applications folder first and run this again from there (now it is in %1)</source>
        <translation>请先把 PinDesk.app 移到“应用程序”文件夹，再从那里运行一次（现在它在 %1）</translation>
    </message>
    <message>
        <source>No global hotkeys (set them under “Options → Global hotkeys…” in the tray menu)</source>
        <translation>没有全局热键（在托盘菜单“选项 → 全局热键…”里设置）</translation>
    </message>
    <message>
        <source>Open System Settings</source>
        <translation>打开系统设置</translation>
    </message>
    <message>
        <source>The program is %1</source>
        <translation>程序在 %1</translation>
    </message>
    <message>
        <source>This program has to be started from PinDesk.app</source>
        <translation>这个程序必须从 PinDesk.app 启动</translation>
    </message>
    <message>
        <source>macOS does not allow PinDesk to record the screen yet, so there is nothing to select from.

Switch PinDesk on under Privacy &amp; Security → Screen &amp; System Audio Recording, then quit PinDesk from its menu and start it again.</source>
        <translation>macOS 还没有允许 PinDesk 录制屏幕，所以没有画面可以框选。

请在“隐私与安全性 → 录屏与系统录音”里打开 PinDesk，然后从它的菜单退出，再重新启动。</translation>
    </message>
    <message>
        <source>ScreenCaptureKit, screen by screen</source>
        <translation>ScreenCaptureKit 逐屏取图</translation>
    </message>
    <message>
        <source>macOS does not allow PinDesk to record the screen yet. Switch it on under System Settings → Privacy &amp; Security → Screen &amp; System Audio Recording, then quit PinDesk and start it again</source>
        <translation>macOS 还没有允许 PinDesk 录制屏幕。请在“系统设置 → 隐私与安全性 → 录屏与系统录音”里打开它，然后退出 PinDesk 再重新启动</translation>
    </message>
</context>
</TS>
