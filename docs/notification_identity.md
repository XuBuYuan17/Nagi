# Notification mirror: developer identity test

Nagi uses the public Windows.UI.Notifications.Management.UserNotificationListener.
The ordinary standalone EXE, portable ZIP and Inno Setup installer are unchanged.
Real notification mirroring requires a registered package identity with the
`uap3:userNotificationListener` capability and explicit Windows user permission.
The sample card is separately labeled and works without identity.

## Optional isolated developer test (Windows only)

Use a cloud-built v0.11+ EXE. No local compiler is needed. Only test this on a
machine already permitted to register developer packages. No script changes
Developer Mode, installs certificates, registers a package, or alters security
settings.

From the repository root, using Windows PowerShell:

```powershell
.\scripts\prepare-notification-test.ps1 -ExePath C:\path\to\Nagi-windows-x64.exe -OutputDirectory C:\path\to\nagi-notification-test
```

The helper creates an isolated loose package layout containing Nagi.exe, the
manifest and three placeholder logos. Exit ordinary Nagi first (single-instance).
If you explicitly choose to register the developer layout, and Windows policy
allows it:

```powershell
Add-AppxPackage -Register 'C:\path\to\nagi-notification-test\AppxManifest.xml'
$p = Get-AppxPackage -Name Nagi.NotificationTest
explorer.exe "shell:AppsFolder\$($p.PackageFamilyName)!Nagi"
```

Do not bypass enterprise restrictions or change security policy to make this
test work. If registration fails, report the error. Launch via the registered
application entry, not by assuming the ordinary EXE has identity. In tray
Diagnostics verify package identity. In Notifications choose Mirror new
notifications, read the explanation and grant access via the Windows consent UI.
By default only the originating app name is shown; text preview is a separate
explicit choice. The Windows notification remains unchanged. On lock, pause,
dismissal, replacement, or expiration the card is cleared. Existing notification
history is not replayed. Windows shell quiet-state checks are best effort and
must be validated against Do Not Disturb and Focus modes on actual systems.

To remove the optional test package, exit it, then (after confirming the name):

```powershell
Get-AppxPackage -Name Nagi.NotificationTest | Remove-AppxPackage
```

Do not enable startup from the temporary developer package. Its settings may
be redirected by Windows packaged desktop app virtualization; no isolation of
all settings from the ordinary EXE is promised. Test packaging, access prompts,
event delivery while the tray process is in the background, revocation, and
unregistration remain unverified. The helper is not run by either workflow.
For production, investigate a signed sparse identity package integrated with
the existing installer; do not change the three normal artifacts until the
owner approves a distribution decision.

## References

- https://learn.microsoft.com/en-us/windows/apps/develop/notifications/app-notifications/notification-listener
- https://learn.microsoft.com/en-us/uwp/schemas/appxpackage/uapmanifestschema/element-uap3-capability
- https://learn.microsoft.com/en-us/windows/apps/desktop/modernize/grant-identity-to-nonpackaged-apps

## v0.16 云端 MSIX 产物

Test packages 额外生成独立 artifact `Nagi-notification-test-UNSIGNED`，
由 MakeAppx 从当前版本 EXE 生成完整测试 MSIX，带 SHA256 校验文件。
未签名的 MSIX 不是正式可安装发行包。正常三种 x64 产物不变。
可以在有合法签名证书的开发环境中，用 Windows SDK SignTool 对该测试包签名；
证书主题必须匹配测试清单中的 CN=NagiDev，且目标机器应已通过合法途径信任证书。
不要绕过签名或系统策略。安装和卸载由用户明确发起，未自动执行。
生产 sparse identity 仍需正式证书、匹配 EXE 清单、安装器集成与真实权限验收。
通知过滤仅保存一个明确选择的应用 AUMID，不保存消息正文或历史。
