   module.exports = async function (context, documents) {
     context.bindings.signalRMessages = documents.map(doc => ({
       target: "newReading",
       arguments: [doc]
     }));
     context.log(`Broadcast ${documents.length} reading(s)`);
   };
