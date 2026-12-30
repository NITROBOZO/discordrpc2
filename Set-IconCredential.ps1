param(
    [Parameter(Mandatory)][ValidatePattern('^[0-9]{17,20}$')][string]$ApplicationId,
    [SecureString]$Token = (Read-Host 'Discord application bot token' -AsSecureString)
)
$ErrorActionPreference = 'Stop'
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class IconCredentials {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct Credential {
        public uint Flags, Type;
        public string TargetName, Comment;
        public long LastWritten;
        public uint CredentialBlobSize;
        public IntPtr CredentialBlob;
        public uint Persist, AttributeCount;
        public IntPtr Attributes;
        public string TargetAlias, UserName;
    }
    [DllImport("advapi32.dll", EntryPoint="CredWriteW", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern bool Write(ref Credential credential, uint flags);
}
"@
$ptr = [Runtime.InteropServices.Marshal]::SecureStringToGlobalAllocAnsi($Token)
try {
    $value = [Runtime.InteropServices.Marshal]::PtrToStringAnsi($ptr)
    if ($value -notmatch '^[A-Za-z0-9_.-]+$') { throw 'Unexpected token format.' }
    try {
        $app = Invoke-RestMethod 'https://discord.com/api/v10/applications/@me' -UserAgent 'DiscordBot (https://github.com/NITROBOZO/discordrpc2, 5.0.6)' -Headers @{Authorization="Bot $value"} -MaximumRedirection 0 -TimeoutSec 15
    } catch { throw 'Discord could not verify the bot token. Check that it is the token from the Bot page.' }
    if ($app.id -ne $ApplicationId) { throw 'Wrong application. Nothing stored.' }
    $cred = New-Object IconCredentials+Credential
    $cred.Type = 1
    $cred.Persist = 2
    $cred.TargetName = "GDDiscordIcon/$ApplicationId"
    $cred.UserName = $ApplicationId
    $cred.CredentialBlob = $ptr
    $cred.CredentialBlobSize = $value.Length
    if (![IconCredentials]::Write([ref]$cred, 0)) { throw 'Windows could not save the credential.' }
    Write-Output "Verified and saved credential for $ApplicationId"
} finally {
    [Runtime.InteropServices.Marshal]::ZeroFreeGlobalAllocAnsi($ptr)
    $value = $null
}
