# Cloning Pairing Data from one Device to another

### DomusKit Pairing Data

Even though two different ESP32 devices may be running the exact same sketch, they are nevertheless distinct.  This is because every DomusKit Accessory has unique 17-character Device ID, a unique 32-byte long-term public key (LTPK), and a unique 64-byte long-term secret key (LTSK).  When DomusKit is run for the first time on a new device, it looks for these data in the device's non-volatile storage (NVS) memory.  If it is found, the data is loaded for use.  If not found, DomusKit generates a new set of random keys, and saves this data in the NVS.  The data is permanently stored, though can be erased by typing 'H' into the CLI, which causes DomusKit to generate a new set of random keys upon the next reboot.

When DomusKit is initially paired to HomeKit, the 36-character Device ID and 32-byte LTPK for one or more HomeKit Controllers is securely transmitted to the DomusKit Accessory.  These keys are then saved in the device's NVS for permanent retention (though can be erased by the 'H' command).

Collectively, the Accessory Device ID, LTPK and LTSK, along with the Device ID and LTPK for each paired Controller, is known as the device's *Pairing Data*.  You can view the Pairing Data (except for the LTSK) for any DomusKit Accessory by typing 's' into the CLI.  Here is an example:

```
*** DomusKit Status ***

IP Addresses:      IPv4 = 192.168.1.205  IPv6 = ::  (Band: 2.4 GHz  RSSI=-59  BSSID=34:98:B5:DB:3E:C0)

Accessory ID:      77:D2:F6:99:CE:65                               LTPK: 346A544A876B124E50F9E3CC276A29D23E8B5DD0590138AA59C833A0D2096E37
Paired Controller: A487DE69-81C3-B5ED-8762-C3B9A987F967   (admin)  LTPK: EE12A678DD56C4E9C0D935A341B8E6C6C098A6B3E6D4C5F5F914A54C9E85BA76
Paired Controller: 449AD09E-109D-3EB5-25B4-8A04E5C57D65   (admin)  LTPK: 34A6B57DE881A75B647D2C9C68E76745A3B466577D19E4C78A67A68C4ED959B8

Client #2: 192.168.1.29 ID=A487DE69-81C3-B5ED-8762-C3B9A987F967   (admin)

*** End Status ***
```

### Cloning a DomusKit Device

Because every device has a unique set of Pairing Data, it is not possible to simply swap a device that is already paired to HomeKit with another one that is not yet paired - the Device IDs will be different and the second device will need to be separately paired.

This can present a problem if you need to swap out a device (perhaps because it has malfunctioned or was damaged) and you have created a lot of custom automations and scenes for the device from within the Home App.  The new device you use to replace the old device will be seen as a completely new Accessory by HomeKit, and will not be connected with any automations or scenes associated with the old device. In fact, if your unpair the old device, automations and scenes specific to that device will be lost.

To solve this problem you need to be able to replace the broken device with a new device, but *without* unpairing the old device or re-pairing the new device.  This requires the new device to be initialized not with a new set of randomly-generated Device IDs, LTPKs and LTSKs, but rather with the *same* Pairing Data as the old device.

Fortunately, DomusKit provides a methods for "cloning" the Pairing Data from one device to another.  This means you can swap out a broken device for a new device without HomeKit knowing the difference (provided it is running the same sketch of course).  In fact, you can even swap out an ESP32 for an ESP32-S2, or ESP32-C3.  As long as the sketch is the same, once you clone the Pairing Data the devices are effectively hot-swappable.

Cloning DomusKit's Pairing Data is a two-step process.  First you output the Pairing Data from one device to the Serial Monitor, then you copy and paste this data into the Serial Monitor of the second device.  Of course if the first device is completely broken you will not be able to output its Pairing Data.  If you create a lot of automations in HomeKit you may want to output the Pairing Data from each of your devices and save it in a plain text file for later use should any device need to be replaced in the future.

#### Step 1: Type 'P' into the Serial Monitor CLI of the first device to output its Pairing Data

Unlike the 's' command, the 'P' command compresses all the Pairing Data into *base-64* chunks to make it easier to copy and paste as follows:

```
*** Pairing Data used for Cloning another Device

Accessory data:  ZzbH11I8uNx47Y3Bapq3axQfY5uPOrDfC8D2Q6ke2NwWqat/IGa/6ll8xyY8AShMYO2q6h8gZr/qWXzHJjwBKExg7arqFnNsfXUjy43HgNzc6RDI6RjY6OTk6Q0U6NjUb7mHwbmWzrEWca+5frayfmp=
Controller data: YaNJH5JYDAQE4NjI0NTAwNy02Mi1FRUY4ODNENTA2NjdDvTRGLTRBRDEtQjkwRXFM1On32PKvumS+0YgVMaEo53X/TYNzg==
Controller data: MEUwLTREMEUtODk3Ni0yMjBDREQ2RDUxMjjmah3s+Je0GkmAQE0NDQ1NUE2Ni1ExIUkujzeyWfCCRWol/xecsVkjAIYDRQ==

*** End Pairing Data
```

The first line completely encodes the Pairing Data for the DomusKit Accessory.  The second two lines encode the Pairing Data for two Controllers that HomeKit is using to control the DomusKit device.  Note your system may only have one Controller, or it may have more than two.  The number of Controllers depends on your HomeKit network, how it is configured, what devices you have (Apple TVs, HomePods, etc.) and what version of iOS you are running.

Copy this data, exactly as is, from the CLI and save it in a text file.  Make sure not to lose any trailing equal signs as they are part of the base&#8209;64 data!

Next, power down the first device, or at least remove it from the WiFi network to avoid potential duplications of two devices running on the same network with identical Pairing Data (HomeKit will likely not behave if this occurs).  If the second device is not plugged in, do so now and open its Serial Monitor.

#### Step 2: Type 'C' into the Serial Monitor CLI of the second device to input the Pairing Data you just saved from the first device

DomusKit will begin by asking you for the Accessory Pairing Data. Copy and paste this data (it's the first set of base-64 data output in Step 1 above) directly into the Serial Monitor input window and hit return.  If you copied the data correctly it will be accepted and DomusKit will display the Device ID that was encoded in the data (it does not bother to display the LTPK and LTSK data).  The Device ID should match that of the orignal device.

If you copied or pasted the data incorrectly, DomusKit will let you know there is a problem, cancel the process, and reboot without making any changes.  You can also cancel the process by simply hitting return after typing 'P' *without* entering any data (this does not cause a reboot, since no data was changed).

After the Accessory data is accepted, DomusKit will then ask for Controller data.  Copy and paste this base-64 data from one of the Controllers in the saved text file directly into the Serial Monitor input window and hit return.  As before, if you copied and pasted correctly, DomusKit will accept the data and display the Device ID of the Controller.  If you copied and pasted incorrectly, DomusKit will inform you of the error, cancel the process, and reboot without making any changes.

Assuming the data for the first Controller has been accepted, DomusKit will ask you to repeat the process for any other Controllers you may have.  Keep repeating the process for copying and pasting the Pairing Data for each Controller.  When you have input the Pairing Data for all Controllers, simply hit return without entering any data when asked for the next Controller.  An empty response tells DomusKit you are done adding Controller data.

Finally, DomusKit will ask you to confirm saving the new data.  Type either 'y' to confirm (yes) or 'n' to cancel (no).  If you type 'n', DomusKit will reboot without saving any of the changes.

If you type 'y', DomusKit will save all of the new Pairing Data in the device's NVS and reboot.  Upon restarting, this second device will be a perfect clone of the first device and HomeKit should recognize it as if it were the original.  You will not need to re-pair the device or make any other changes to the Home App.
  
❗Caution: Do NOT run two devices on the same HomeKit network with the same Pairing Data.  If you want to experiment by Cloning a working device onto a second device, make sure to unplug the first device before cloning the data onto the second device.  When you are finished experimenting, type 'H' into the CLI of one of the devices so the cloned Pairing Data will be erased and re-generated into something once again unique, allowing you to plug both devices in at the same time without conflict.

### Programmatically Retrieving a Device's Pairing Data

As an alternative to using the 'P' CLI Command to display a device's Pairing Data on the Serial Monitor, you can also retrieve this information programmatically from within your sketch using `domusKit.getPairingInfo()` for the Accessory Pairing Data, and the `pairingInfo()` method implemented for the Controller linked list for each Controller's Pairing Data.  For example, the 'P' CLI Command itself uses these methods to retreive and display a device's Pairing Data as follows:

```C++
// Extract and print the same data Pairing Data that DomusKit prints to the Serial Monitor when using the 'P' CLI command

Serial.printf("\n*** Pairing Data used for Cloning another Device\n\n");

char *buf;      // declare a character buffer into which the pairing data will be stored

Serial.printf("Accessory data:  %s\n", domusKit.getPairingInfo(&buf) );    // pass the pointer to your buffer - the function will return this same buffer filled with the Device Pairing Data
free(buf);                                                                 // don't forget de-allocate the memory the getPairingInfo method allocated to store the Pairing Data

for(auto it=domusKit.controllerListBegin(); it!=domusKit.controllerListEnd(); ++it){    // create an iterator to loop over all Paired Controllers
  Serial.printf("Controller data: %s\n", it->getPairingInfo(&buf));                     // you can use the same buffer declared above
  free(buf);                                                                            // always de-allocate the space allocated before using the buffer again
}

Serial.printf("\n*** End Pairing Data\n\n");
```
  
---

[↩️](../README.md) Back to the Welcome page


