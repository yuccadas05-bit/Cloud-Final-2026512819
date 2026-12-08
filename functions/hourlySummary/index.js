const MY_DEVICE = "s16-2026512819";

function stats(values) {
  const sum = values.reduce((a, b) => a + b, 0);
  return {
    avg: Math.round((sum / values.length) * 100) / 100,
    min: Math.min(...values),
    max: Math.max(...values)
  };
}

module.exports = async function (context, myTimer) {
  const now = new Date();
  const start = new Date(now.getTime() - 60 * 60 * 1000);   // one hour ago

  // readings comes from the Cosmos DB input binding (newest first)
  const all = context.bindings.readings || [];
  const lastHour = all.filter(r => new Date(r.receivedAt) >= start);

  if (lastHour.length === 0) {
    context.log("hourlySummary: no readings in the last hour, nothing stored");
    return;
  }

  const t = stats(lastHour.map(r => r.temperature));
  const h = stats(lastHour.map(r => r.humidity));
  const x = stats(lastHour.map(r => r.humidex));

  context.bindings.outputSummary = {
    id: `summary-${MY_DEVICE}-${now.toISOString()}`,
    type: "summary",
    deviceId: MY_DEVICE,                 // partition key of the container
    scenario: "S16",
    periodStart: start.toISOString(),
    periodEnd: now.toISOString(),
    count: lastHour.length,
    tempAvg: t.avg, tempMin: t.min, tempMax: t.max,
    humAvg: h.avg, humMin: h.min, humMax: h.max,
    humidexAvg: x.avg, humidexMin: x.min, humidexMax: x.max
  };

  context.log(`hourlySummary: stored summary of ${lastHour.length} reading(s)`);
};
