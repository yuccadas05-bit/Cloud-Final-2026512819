// ---- Card S16: humidex and status ----
function calcHumidex(t, rh) {
  const e = 6.112 * Math.pow(10, (7.5 * t) / (237.7 + t)) * rh / 100;
  return Math.round((t + 0.5555 * (e - 10)) * 100) / 100;
}

// h must be the ROUNDED humidex
function getStatus(h) {
  if (h < 30) return "NO DISCOMFORT";
  if (h < 40) return "SOME DISCOMFORT";
  if (h < 46) return "GREAT DISCOMFORT";
  return "DANGEROUS";
}

const MY_DEVICE = "s16-2026512819";

module.exports = async function (context, eventHubMessages) {
   const docs = [];


   eventHubMessages.forEach((message, i) => {
       let data = message;
       if (typeof data === 'string') {
           try {
               data = JSON.parse(data);
           } catch (err) {
               context.log.error('Not valid JSON, skipped:', message);
               return;
           }
       }


       const props = (context.bindingData.systemPropertiesArray || [])[i] || {};
       const deviceId = props['iothub-connection-device-id'] || data.deviceId || 'unknown';

       // only my scenario device
       if (!deviceId.startsWith(MY_DEVICE)) return;

       const t = Number(data.temperature);
       const rh = Number(data.humidity);
       if (!Number.isFinite(t) || !Number.isFinite(rh)) return;

       const humidex = calcHumidex(t, rh);

       docs.push({
           id: `${context.invocationId}-${i}`,
           deviceId: deviceId,
           scenario: data.scenario,
           temperature: t,
           humidity: rh,
           humidex: humidex,
           status: getStatus(humidex),
           highTemp: t > 30,
           receivedAt: new Date().toISOString()
       });
   });

   if (docs.length === 0) return;

   // Save to Cosmos DB
   context.bindings.outputDocuments = docs;


   // Push the same readings to every dashboard connected to the "sensors" hub
   context.bindings.signalRMessages = docs.map(doc => ({
       target: "newReading",
       arguments: [{
           deviceId: doc.deviceId,
           scenario: doc.scenario,
           temperature: doc.temperature,
           humidity: doc.humidity,
           humidex: doc.humidex,
           status: doc.status,
           highTemp: doc.highTemp,
           receivedAt: doc.receivedAt
       }]
   }));


   context.log(`Saved and broadcast ${docs.length} reading(s)`);
};
