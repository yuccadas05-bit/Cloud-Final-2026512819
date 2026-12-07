module.exports = async function (context, req) {
   // Filled in by the Cosmos DB input binding before this code runs
   const readings = context.bindings.readings || [];


   context.log(`Returning ${readings.length} reading(s)`);


   context.res = {
       status: 200,
       headers: { "Content-Type": "application/json" },
       body: {
           count: readings.length,
           readings: readings
       }
   };
};
