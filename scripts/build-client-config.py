#!/usr/bin/env python3
"""Build the client helper and patches using a .NET 8 SDK and .NET 4.x references."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--dotnet', default=shutil.which('dotnet') or 'dotnet')
p.add_argument('--framework-dir', type=Path, required=True, help='Directory containing .NET Framework mscorlib.dll and System.dll')
p.add_argument('--original-dir', type=Path, required=True, help='Unmodified ParseOctane.dll and Parse.NetFx45.dll')
a = p.parse_args()
root = Path(__file__).resolve().parent.parent
build = root/'build'
build.mkdir(exist_ok=True)
sdk = subprocess.check_output([a.dotnet,'--list-sdks'],text=True).splitlines()
version, location = sdk[-1].split(' ',1)
csc = Path(location.strip('[]'))/version/'Roslyn/bincore/csc.dll'
subprocess.run([a.dotnet,str(csc),'/nologo','/target:library','/nostdlib+','/optimize+',
                '/keyfile:'+str(root/'Managed/ReRiff.snk'),
                '/out:'+str(build/'ReRiff.ClientConfig.dll'),
                '/reference:'+str(a.framework_dir/'mscorlib.dll'),'/reference:'+str(a.framework_dir/'System.dll'),'/reference:'+str(a.framework_dir/'System.Core.dll'),'/reference:'+str(a.framework_dir/'System.Web.Extensions.dll'),
                str(root/'ClientConfig/ClientConfig.cs'), str(root/'ClientConfig/TempoTrace.cs'), str(root/'ClientConfig/SectionTrace.cs'), str(root/'Shared/LastFm.cs'), str(root/'ClientConfig/LastFmNative.cs'), str(root/'ClientConfig/LastFmService.cs'), str(root/'ClientConfig/ListenBrainzService.cs'), str(root/'Shared/ListenBrainz.cs'), str(root/'ClientConfig/KanaSearch.cs'), str(root/'ClientConfig/PickerSearchIndex.cs'), str(root/'ClientConfig/LibrarySearchCache.cs'), str(root/'ClientConfig/LibrarySearchScan.cs'), str(root/'ClientConfig/NativeReelBridge.cs'), str(root/'ClientConfig/ModArchiveCache.cs'), str(root/'ClientConfig/CarSlotRegistry.cs'), str(root/'ClientConfig/CarSlotMigration.cs'), str(root/'ClientConfig/NativeCarConfig.cs'), str(root/'ClientConfig/CarModComposer.cs'), str(root/'ClientConfig/CarModStrings.cs'), str(root/'ClientConfig/ModCarCache.cs'), str(root/'ClientConfig/LiveryModComposer.cs'), str(root/'ClientConfig/CarSaveEnvelope.cs'), str(root/'ClientConfig/CarSaveRuntime.cs'), str(root/'ClientConfig/NativeModCache.cs'), str(root/'ClientConfig/CustomsUnlocks.cs'), str(root/'ClientConfig/HudToggle.cs'), str(root/'ClientConfig/CarFallback.cs'), str(root/'ClientConfig/GhostCarTest.cs'), str(root/'Shared/GhostCarTestFormat.cs'), str(root/'ClientConfig/NativePickerSearch.cs'), str(root/'ClientConfig/CachedGhost.cs'), str(root/'ClientConfig/Singleplayer.cs'), str(root/'ClientConfig/ProgressionDomain.cs'), str(root/'ClientConfig/ProgressionRemote.cs'), str(root/'ClientConfig/ProgressionStore.cs'), str(root/'ClientConfig/ProgressionCheckpoints.cs'), str(root/'ClientConfig/ProgressionNative.cs'), str(root/'ClientConfig/ProgressionView.cs'), str(root/'ClientConfig/ProgressionRank.cs'), str(root/'ClientConfig/ProgressionGhost.cs'), str(root/'ClientConfig/ProgressionBalance.cs'), str(root/'ClientConfig/ProgressionRewards.cs'), str(root/'ClientConfig/ProgressionEconomy.cs'), str(root/'ClientConfig/ProgressionPurchaseTest.cs'), str(root/'Shared/Logging.cs'), str(root/'Shared/ConfigFiles.cs')],check=True)
subprocess.run([a.dotnet,'build',str(root/'Patcher/Patcher.csproj'),'-c','Release','-o',str(build/'patcher')],check=True)
for name in ('ParseOctane.dll','Parse.NetFx45.dll'):
    command = [a.dotnet,str(build/'patcher/Patcher.dll')]
    if name == 'Parse.NetFx45.dll': command.append('--offline-gate')
    subprocess.run(command+[str(a.original_dir/name),str(build/'ReRiff.ClientConfig.dll'),str(build/name)],check=True)
subprocess.run([sys.executable, str(root/'scripts/build-news-headers.py'), '--dotnet', a.dotnet,
                '--framework-dir', str(a.framework_dir), '--input', str(build/'Parse.NetFx45.dll')], check=True)
shutil.copy2(build/'news-headers/Parse.NetFx45.dll', build/'Parse.NetFx45.dll')
