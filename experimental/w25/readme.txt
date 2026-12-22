reTTYx Z860 W25 / SD-only RAM reference
Use a charged SL-C860. Boot the original Sharp Linux WITHOUT CF.
Insert the SD and disconnect AC. In the Sharp terminal:
su
sh /mnt/card/w25.sh

No installation in internal memory. Keep lid open. Do not remove the SD
while the screen is dark. A 10-second check and two 10-minute RTC sleeps
run automatically. Expect power off in about 21-23 minutes.
When STOP appears, take a photo. Logs are in data/w25/test.log on SD.
This measures battery ADC with an SD present, not an installation on SD.
