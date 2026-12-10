set -x
cd ~/tools
gh release download Tools -R JebetrexxMC/Zumiez -p 'android-ndk-r30-linux.zip' && unzip -q android-ndk-r30-linux.zip && rm android-ndk-r30-linux.zip
curl -sL -o jdk.tgz https://api.adoptium.net/v3/binary/latest/17/ga/linux/x64/jdk/hotspot/normal/eclipse && mkdir jdk && tar xzf jdk.tgz -C jdk --strip-components=1 && rm jdk.tgz
curl -sL -o clt.zip https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip && mkdir -p sdk/cmdline-tools && unzip -q clt.zip -d sdk/cmdline-tools && mv sdk/cmdline-tools/cmdline-tools sdk/cmdline-tools/latest && rm clt.zip
export JAVA_HOME=~/tools/jdk PATH=~/tools/jdk/bin:$PATH
yes | sdk/cmdline-tools/latest/bin/sdkmanager --sdk_root=$HOME/tools/sdk "platforms;android-34" "build-tools;34.0.0" >/dev/null
echo DONE
