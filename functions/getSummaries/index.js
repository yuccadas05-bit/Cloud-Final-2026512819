module.exports = async function (context, req) {
   const summaries = context.bindings.summaries || [];

   context.res = {
       status: 200,
       headers: { "Content-Type": "application/json" },
       body: {
           count: summaries.length,
           summaries: summaries
       }
   };
};
