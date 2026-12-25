param(
    [Parameter(Mandatory = $true)][string]$Fragments,
    [Parameter(Mandatory = $true)][string]$OutManifest
)

$ErrorActionPreference = 'Stop'

$sb = [System.Text.StringBuilder]::new()
[void]$sb.AppendLine("<?xml version='1.0' encoding='utf-8' standalone='yes'?>")
[void]$sb.AppendLine("<assembly manifestVersion='1.0'")
[void]$sb.AppendLine("    xmlns:asmv3='urn:schemas-microsoft-com:asm.v3'")
[void]$sb.AppendLine("    xmlns:winrtv1='urn:schemas-microsoft-com:winrt.v1'")
[void]$sb.AppendLine("    xmlns='urn:schemas-microsoft-com:asm.v1'>")

$fragmentList = $Fragments -split ';' | Where-Object { $_ -and (Test-Path $_) }
foreach ($fragPath in $fragmentList) {
    [xml]$doc = Get-Content -LiteralPath $fragPath -Raw -Encoding UTF8
    $nsmgr = New-Object System.Xml.XmlNamespaceManager($doc.NameTable)
    $nsmgr.AddNamespace('m', 'http://schemas.microsoft.com/appx/manifest/foundation/windows10')

    $servers = $doc.SelectNodes('./m:Fragment/m:Extensions/m:Extension/m:InProcessServer', $nsmgr)
    foreach ($srv in $servers) {
        $dllFile = $srv.SelectSingleNode('./m:Path', $nsmgr).InnerText
        if ($dllFile -eq 'PushNotificationsLongRunningTask.ProxyStub.dll' -or $dllFile -eq 'Microsoft.Windows.Widgets.dll') {
            continue
        }
        [void]$sb.AppendLine("    <asmv3:file name='$dllFile'>")
        $classes = $srv.SelectNodes('./m:ActivatableClass', $nsmgr)
        foreach ($cls in $classes) {
            $typeName = $cls.GetAttribute('ActivatableClassId')
            $threading = $cls.GetAttribute('ThreadingModel')
            [void]$sb.AppendLine("        <winrtv1:activatableClass name='$typeName' threadingModel='$threading'/>")
        }
        [void]$sb.AppendLine('    </asmv3:file>')
    }

    $stubs = $doc.SelectNodes('./m:Fragment/m:Extensions/m:Extension/m:ProxyStub', $nsmgr)
    foreach ($ps in $stubs) {
        $dllFile = $ps.SelectSingleNode('./m:Path', $nsmgr).InnerText
        if ($dllFile -eq 'PushNotificationsLongRunningTask.ProxyStub.dll' -or $dllFile -eq 'Microsoft.Windows.Widgets.dll') {
            continue
        }
        $classId = $ps.GetAttribute('ClassId')
        $interfaces = $ps.SelectNodes('./m:Interface', $nsmgr)
        if ($interfaces.Count -gt 0) {
            [void]$sb.AppendLine("    <asmv3:file name='$dllFile'>")
            if ($classId) {
                [void]$sb.AppendLine("        <asmv3:comClass clsid='{$classId}'/>")
            }
            foreach ($iface in $interfaces) {
                $iid = $iface.GetAttribute('InterfaceId')
                $name = $iface.GetAttribute('Name')
                [void]$sb.AppendLine("        <asmv3:comInterfaceProxyStub name='$name' iid='{$iid}'/>")
            }
            [void]$sb.AppendLine('    </asmv3:file>')
        }
    }
}

[void]$sb.AppendLine('</assembly>')
$outDir = Split-Path -Parent $OutManifest
if ($outDir) { New-Item -ItemType Directory -Force -Path $outDir | Out-Null }
[System.IO.File]::WriteAllText($OutManifest, $sb.ToString(), [System.Text.UTF8Encoding]::new($false))
